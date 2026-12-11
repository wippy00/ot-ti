#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <FreeRTOS.h>
#include <queue.h>
#include <task.h>

#include <openthread/error.h>
#include <openthread/ip6.h>
#include <openthread/message.h>
#include <openthread/thread.h>

#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/chipinfo.h)
#include DeviceFamily_constructPath(driverlib/sys_ctrl.h)

#include <ti/common/nv/nvintf.h>
#include <ti/common/nv/nvocmp.h>

#include "oad.h"
#include "otstack.h"
#include "otsupport/otrtosapi.h"
#include "utils/debug.h"

#define OAD_PROC_QUEUE_MAX_MSG 11

static otCoapResource sFwvResource;
static otCoapResource sNtfResource;
static QueueHandle_t  sOadQueue = NULL;
static downloadInfo_t sDownloadInfo;
static NVINTF_nvFuncts_t sNvoctpOADFps = { 0 };

uint8_t OAD_infoSet(void *p, uint16_t length, uint8_t index)
{
    NVINTF_itemID_t id;

    if (sNvoctpOADFps.writeItem == NULL || p == NULL)
    {
        return 0;
    }

    id.systemID = NVINTF_SYSID_APP;
    id.itemID   = NV_OAD_ID;
    id.subID    = index;

    return !sNvoctpOADFps.writeItem(id, length, p);
}

uint8_t OAD_infoGet(void *p, uint16_t length, uint8_t index)
{
    NVINTF_itemID_t id;

    if (sNvoctpOADFps.readItem == NULL || p == NULL)
    {
        return 0;
    }

    id.systemID = NVINTF_SYSID_APP;
    id.itemID   = NV_OAD_ID;
    id.subID    = index;

    return !sNvoctpOADFps.readItem(id, 0, length, p);
}

#ifdef OAD_SELFTEST_NVS
#define OAD_NVS_SELFTEST_MARKER 0x4F414454UL
#define OAD_NVS_SELFTEST_COUNT  0x12345678UL

static void OADSelftestNvs(void)
{
    uint32_t marker = 0U;
    uint32_t count  = 0U;
    uint32_t zero   = 0U;
    uint8_t  pause  = 0U;
    uint8_t  zero8  = 0U;
    uint8_t  gotMarker;
    uint8_t  gotCount;
    uint8_t  gotPause;

    gotMarker = OAD_infoGet(&marker, sizeof(marker), NVS_LAST_BLOCK);
    gotCount  = OAD_infoGet(&count, sizeof(count), NVS_BLOCK_COUNT);
    gotPause  = OAD_infoGet(&pause, sizeof(pause), NVS_PAUSE);

    if (gotMarker && gotCount && gotPause &&
        marker == OAD_NVS_SELFTEST_MARKER &&
        count == OAD_NVS_SELFTEST_COUNT &&
        pause == 1U)
    {
        logMessage("OAD: selftest nvs PASS marker=0x%08lX count=0x%08lX pause=%u",
                   (unsigned long)marker,
                   (unsigned long)count,
                   (unsigned int)pause);

        (void)OAD_infoSet(&zero, sizeof(zero), NVS_LAST_BLOCK);
        (void)OAD_infoSet(&zero, sizeof(zero), NVS_BLOCK_COUNT);
        (void)OAD_infoSet(&zero8, sizeof(zero8), NVS_PAUSE);
        return;
    }

    logMessage("OAD: selftest nvs no valid state (ok=%u/%u/%u marker=0x%08lX count=0x%08lX pause=%u)",
               (unsigned int)gotMarker,
               (unsigned int)gotCount,
               (unsigned int)gotPause,
               (unsigned long)marker,
               (unsigned long)count,
               (unsigned int)pause);

    marker = OAD_NVS_SELFTEST_MARKER;
    count  = OAD_NVS_SELFTEST_COUNT;
    pause  = 1U;

    if (OAD_infoSet(&marker, sizeof(marker), NVS_LAST_BLOCK) &&
        OAD_infoSet(&count, sizeof(count), NVS_BLOCK_COUNT) &&
        OAD_infoSet(&pause, sizeof(pause), NVS_PAUSE))
    {
        logMessage("OAD: selftest nvs written; reset to verify");
    }
    else
    {
        logMessage("OAD: selftest nvs FAIL write");
    }
}
#endif

static void    sendImageBlockRequest(void);
static void    blockRequestCallback(void *aContext, otMessage *aMessage,
                                    const otMessageInfo *aMessageInfo, otError aResult);
static uint8_t processImageBlock(targetQElement_t *element);
static uint8_t writeImageBlock(imgBlockResponse_t *response);

static const uint8_t sImageID[8]        = OAD_IMAGE_ID_BYTES;
static const char    sFirmwareVersion[] = "sv:0001 bv:01";

static void handleNotify(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo)
{
    otInstance *instance = (otInstance *)aContext;
    otMessage  *response;
    otError     error;
    uint8_t     status;

    response = otCoapNewMessage(instance, NULL);
    if (response == NULL)
    {
        logMessage("OAD: notify response allocation failed");
        return;
    }

    error = otCoapMessageInitResponse(response, aMessage,
                                      OT_COAP_TYPE_ACKNOWLEDGMENT,
                                      OT_COAP_CODE_VALID);
    if (error != OT_ERROR_NONE)
    {
        logMessage("OAD: notify response init failed: %s", otThreadErrorToString(error));
        otMessageFree(response);
        return;
    }

    status = enqueMessage(NotifyReq, aContext, aMessage, aMessageInfo, response);
    if (!status)
    {
        logMessage("OAD: notify enqueue failed");
        otMessageFree(response);
    }
}

static void handleFirmwareVersion(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo)
{
    otInstance *instance = (otInstance *)aContext;
    otMessage  *response = otCoapNewMessage(instance, NULL);
    const char *version  = sFirmwareVersion;

    if (response == NULL)
        return;

    otCoapMessageInitResponse(response, aMessage, OT_COAP_TYPE_ACKNOWLEDGMENT, OT_COAP_CODE_CONTENT);
    otCoapMessageSetPayloadMarker(response);
    otMessageAppend(response, version, (uint16_t)strlen(version));
    otCoapSendResponse(instance, response, aMessageInfo);
}

uint8_t enqueMessage(oadEvent_e event, void *context, otMessage *message,
                     const otMessageInfo *messageInfo, otMessage *responseMessage)
{
    targetQElement_t *element;
    uint16_t          offset;
    uint16_t          length;

    (void)context;

    if (message == NULL || messageInfo == NULL || sOadQueue == NULL)
    {
        return 0;
    }

    offset = otMessageGetOffset(message);
    length = otMessageGetLength(message) - offset;

    element = (targetQElement_t *)malloc(sizeof(targetQElement_t) + length);
    if (element == NULL)
    {
        logMessage("OAD: enqueue allocation failed");
        return 0;
    }

    memset(element, 0, sizeof(targetQElement_t) + length);
    element->event           = event;
    element->length          = length;
    element->message         = (uint8_t *)(element + 1);
    element->responseMessage = responseMessage;
    element->messageInfo.address = messageInfo->mPeerAddr;
    element->messageInfo.port    = messageInfo->mPeerPort;

    if (otMessageRead(message, offset, element->message, length) != length)
    {
        logMessage("OAD: enqueue read failed");
        free(element);
        return 0;
    }

    if (xQueueSend(sOadQueue, &element, 0) != pdPASS)
    {
        logMessage("OAD: enqueue queue full");
        free(element);
        return 0;
    }

    app_postEvt(OADQueue);
    return 1;
}

void sendResponse(targetQElement_t *element, uint8_t *data, uint16_t length)
{
    otInstance   *instance = OtInstance_get();
    otMessageInfo info;
    otError       error = OT_ERROR_NONE;
    const otIp6Address *address;

    if (element == NULL || element->responseMessage == NULL)
    {
        return;
    }

    OtRtosApi_lock();

    (void)otCoapMessageSetPayloadMarker(element->responseMessage);
    error = otMessageAppend(element->responseMessage, data, length);

    if (error == OT_ERROR_NONE)
    {
        memset(&info, 0, sizeof(info));
        address = otThreadGetMeshLocalEid(instance);
        info.mSockAddr = *address;
        info.mSockPort = OT_DEFAULT_COAP_PORT;
        info.mPeerAddr = element->messageInfo.address;
        info.mPeerPort = element->messageInfo.port;
        error = otCoapSendResponse(instance, element->responseMessage, &info);
    }

    if (error != OT_ERROR_NONE)
    {
        logMessage("OAD: sendResponse failed: %s", otThreadErrorToString(error));
        otMessageFree(element->responseMessage);
    }

    element->responseMessage = NULL;
    OtRtosApi_unlock();
}

static uint32_t processNotify(targetQElement_t *element)
{
    notifyRequest_t *request;
    notifyResponse_t response;
    uint32_t         blocks;

    if (element == NULL)
    {
        return 0;
    }

    if (element->length < sizeof(notifyRequest_t))
    {
        memset(&response, 0, sizeof(response));
        sendResponse(element, (uint8_t *)&response, sizeof(response));
        return 0;
    }

    request = (notifyRequest_t *)element->message;

    if (OADStorageInit() == 0)
    {
        logMessage("OAD: storage init failed");
        memset(&response, 0, sizeof(response));
        response.imageID = request->imageID;
        response.status  = 0;
        sendResponse(element, (uint8_t *)&response, sizeof(response));
        return 0;
    }

    blocks = isValidNewImage(&request->imageHeader);
    if (blocks == 0)
    {
        logMessage("OAD: image rejected");
        memset(&response, 0, sizeof(response));
        response.imageID = request->imageID;
        response.status  = 0;
        sendResponse(element, (uint8_t *)&response, sizeof(response));
        return 0;
    }

    logMessage("OAD: notify imageID=%d length=%lu blocks=%lu",
               request->imageID,
               (unsigned long)request->imageHeader.length,
               (unsigned long)blocks);

    sDownloadInfo.imageID         = request->imageID;
    sDownloadInfo.totalBlocks     = blocks;
    sDownloadInfo.currentBlock    = 0;
    sDownloadInfo.distributorInfo = element->messageInfo;

    OAD_infoSet(element->message, sizeof(notifyRequest_t), NVS_NTF_REQ);
    OAD_infoSet(&element->messageInfo, sizeof(addressInfo_t), NVS_ADDR_INFO);
    OAD_infoSet(&blocks, sizeof(uint32_t), NVS_BLOCK_COUNT);

    response.imageID = request->imageID;
    response.status  = 1;
    sendResponse(element, (uint8_t *)&response, sizeof(response));

    return blocks;
}

static void sendImageBlockRequest(void)
{
    otInstance        *instance = OtInstance_get();
    imgBlockRequest_t  request;
    otMessage         *message = NULL;
    otMessageInfo      info;
    otError            error;

    request.imageID     = sDownloadInfo.imageID;
    request.blockNumber = sDownloadInfo.currentBlock;
    request.blockCount  = 1;

    logMessage("OAD: requesting block %lu/%lu",
               (unsigned long)sDownloadInfo.currentBlock,
               (unsigned long)sDownloadInfo.totalBlocks);

    OtRtosApi_lock();

    message = otCoapNewMessage(instance, NULL);
    if (message == NULL)
    {
        logMessage("OAD: block request allocation failed");
        OtRtosApi_unlock();
        return;
    }

    otCoapMessageInit(message, OT_COAP_TYPE_CONFIRMABLE, OT_COAP_CODE_GET);
    (void)otCoapMessageGenerateToken(message, DEFAULT_COAP_HEADER_TOKEN_LEN);

    error = otCoapMessageAppendUriPathOptions(message, IMG_URI);
    if (error == OT_ERROR_NONE)
    {
        (void)otCoapMessageSetPayloadMarker(message);
        error = otMessageAppend(message, &request, (uint16_t)sizeof(request));
    }

    if (error == OT_ERROR_NONE)
    {
        memset(&info, 0, sizeof(info));
        info.mSockAddr = *otThreadGetMeshLocalEid(instance);
        info.mSockPort = OT_DEFAULT_COAP_PORT;
        info.mPeerAddr = sDownloadInfo.distributorInfo.address;
        info.mPeerPort = sDownloadInfo.distributorInfo.port;

        error = otCoapSendRequest(instance, message, &info, blockRequestCallback, NULL);
        if (error == OT_ERROR_NONE)
        {
            message = NULL;
        }
    }

    if (error != OT_ERROR_NONE)
    {
        logMessage("OAD: block request failed: %s", otThreadErrorToString(error));
        OAD_abort();
    }

    if (message != NULL)
    {
        otMessageFree(message);
    }

    OtRtosApi_unlock();
}

static void blockRequestCallback(void *aContext, otMessage *aMessage,
                                 const otMessageInfo *aMessageInfo, otError aResult)
{
    otCoapCode code;

    if (aResult != OT_ERROR_NONE)
    {
        logMessage("OAD: block request error: %s", otThreadErrorToString(aResult));
        OAD_abort();
        return;
    }

    code = otCoapMessageGetCode(aMessage);

    if (code >= OT_COAP_CODE_RESPONSE_MIN && code <= OT_COAP_CODE_CONTENT)
    {
        if (!enqueMessage(ImageBlockReq, aContext, aMessage, aMessageInfo, NULL))
        {
            logMessage("OAD: block enqueue failed");
            OAD_abort();
        }
    }
    else if (code >= OT_COAP_CODE_BAD_REQUEST && code <= OT_COAP_CODE_UNSUPPORTED_FORMAT)
    {
        logMessage("OAD: block CoAP error: %d", (int)code);
        OAD_abort();
    }
    else
    {
        logMessage("OAD: block unexpected code: %d", (int)code);
    }
}

static uint8_t writeImageBlock(imgBlockResponse_t *response)
{
    uint8_t  status;
    uint32_t blockNumber = response->blockNumber;

    status = storageWriteBlock(response->blockNumber, response->data, OAD_BLOCK_SIZE);

    if (status == Success)
    {
        OAD_infoSet(&blockNumber, sizeof(blockNumber), NVS_LAST_BLOCK);
    }

    return status;
}

static uint8_t processImageBlock(targetQElement_t *element)
{
    imgBlockResponse_t *response;
    uint8_t             status;

    if (element == NULL || element->length < sizeof(imgBlockResponse_t))
    {
        logMessage("OAD: block too short");
        OAD_abort();
        return 0;
    }

    response = (imgBlockResponse_t *)element->message;

    if (response->imageID != sDownloadInfo.imageID)
    {
        logMessage("OAD: invalid block image ID: %d != %d",
                   response->imageID, sDownloadInfo.imageID);
        OAD_abort();
        return 0;
    }

    if (response->blockNumber != sDownloadInfo.currentBlock)
    {
        logMessage("OAD: invalid block number: %d != %lu",
                   response->blockNumber, (unsigned long)sDownloadInfo.currentBlock);
        OAD_abort();
        return 0;
    }

    status = writeImageBlock(response);
    if (status != Success)
    {
        logMessage("OAD: block write failed: %d", status);
        OAD_abort();
        return status;
    }

    sDownloadInfo.currentBlock++;

    if (sDownloadInfo.currentBlock >= sDownloadInfo.totalBlocks)
    {
        storageStatus_e finalStatus = OADStorage_imageFinalize();

        if (finalStatus == Success)
        {
            logMessage("OAD: download complete; image valid");
            OAD_close();
            logMessage("OAD: rebooting for MCUboot overwrite");
            vTaskDelay(pdMS_TO_TICKS(100));
            SysCtrlSystemReset();
        }
        else
        {
            logMessage("OAD: download complete; finalize failed: %d",
                       (int)finalStatus);
            OAD_abort();
            return (uint8_t)finalStatus;
        }
    }
    else
    {
        sendImageBlockRequest();
    }

    return status;
}

void OAD_processQueue(void)
{
    targetQElement_t *element = NULL;

    if (sOadQueue == NULL)
    {
        return;
    }

    if (xQueueReceive(sOadQueue, &element, 0) != pdPASS)
    {
        return;
    }

    switch (element->event)
    {
        case NotifyReq:
        {
            uint32_t blocks = processNotify(element);

            if (blocks > 0)
            {
                if (OADStorageEraseSlot() == Success)
                {
                    sendImageBlockRequest();
                }
                else
                {
                    logMessage("OAD: cannot erase secondary slot");
                    OAD_abort();
                }
            }
            else
            {
                logMessage("OAD: notify rejected");
            }
            break;
        }

        case FirmwareReq:
        {
            logMessage("OAD: firmware request (TODO)");
            break;
        }

        case ImageBlockReq:
        {
            (void)processImageBlock(element);
            break;
        }

        default:
        {
            logMessage("OAD: unknown OAD event %d", (int)element->event);
            break;
        }
    }

    if (element->responseMessage != NULL)
    {
        OtRtosApi_lock();
        otMessageFree(element->responseMessage);
        OtRtosApi_unlock();
    }

    free(element);
}

static void registrationCallback(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo, otError aResult)
{
    otCoapCode code;

    (void)aContext;
    (void)aMessageInfo;

    if (aResult != OT_ERROR_NONE)
    {
        logMessage("OAD: registration failed: %s", otThreadErrorToString(aResult));
        OAD_abort();
        return;
    }

    code = otCoapMessageGetCode(aMessage);

    if (code >= OT_COAP_CODE_RESPONSE_MIN && code <= OT_COAP_CODE_CONTENT)
    {
        logMessage("OAD: registration accepted (code %d)", (int)code);
        OAD_resume();
    }
    else if (code >= OT_COAP_CODE_BAD_REQUEST && code <= OT_COAP_CODE_UNSUPPORTED_FORMAT)
    {
        logMessage("OAD: registration CoAP error: %d", (int)code);
        OAD_abort();
    }
    else
    {
        logMessage("OAD: registration unexpected code: %d", (int)code);
    }
}

static void sendRegistration(void)
{
    otInstance   *instance = OtInstance_get();
    otMessage    *message  = NULL;
    otMessageInfo info;
    otIp6Address  dest;
    regMessage_t  reg;
    otError       error;

    memset(&reg, 0, sizeof(reg));
    memcpy(reg.imageID, sImageID, sizeof(reg.imageID));
    snprintf(reg.version, sizeof(reg.version), "%s", sFirmwareVersion);
    reg.platformType = (uint8_t)ChipInfo_GetChipType();

    error = otIp6AddressFromString("ff03::2", &dest);
    if (error != OT_ERROR_NONE)
    {
        logMessage("OAD: invalid registration address");
        return;
    }

    logMessage("OAD: sending registration...");

    OtRtosApi_lock();

    {
        const otIp6Address *eid = otThreadGetMeshLocalEid(instance);

        if (eid != NULL)
        {
            memcpy(&reg.ipAddress, eid, sizeof(reg.ipAddress));
        }
    }

    message = otCoapNewMessage(instance, NULL);
    if (message == NULL)
    {
        logMessage("OAD: registration message allocation failed");
        OtRtosApi_unlock();
        return;
    }

    otCoapMessageInit(message, OT_COAP_TYPE_CONFIRMABLE, OT_COAP_CODE_PUT);
    (void)otCoapMessageGenerateToken(message, DEFAULT_COAP_HEADER_TOKEN_LEN);

    error = otCoapMessageAppendUriPathOptions(message, REG_URI);
    if (error == OT_ERROR_NONE)
    {
        (void)otCoapMessageSetPayloadMarker(message);
        error = otMessageAppend(message, &reg, (uint16_t)sizeof(reg));
    }

    if (error == OT_ERROR_NONE)
    {
        memset(&info, 0, sizeof(info));
        info.mSockAddr = reg.ipAddress;
        info.mSockPort = OT_DEFAULT_COAP_PORT;
        info.mPeerAddr = dest;
        info.mPeerPort = OT_DEFAULT_COAP_PORT;

        error = otCoapSendRequest(instance, message, &info, registrationCallback, NULL);
        if (error == OT_ERROR_NONE)
        {
            message = NULL;
            logMessage("OAD: registration sent");
        }
    }

    if (error != OT_ERROR_NONE)
    {
        logMessage("OAD: registration send failed: %s", otThreadErrorToString(error));
        OAD_abort();
    }

    if (message != NULL)
    {
        otMessageFree(message);
    }

    OtRtosApi_unlock();
}

void OAD_close(void)
{
    uint32_t        blocks = 0;
    notifyRequest_t notify;
    addressInfo_t   address;
    uint8_t         paused = 0;

    logMessage("OAD: close");

    memset(&notify, 0, sizeof(notify));
    memset(&address, 0, sizeof(address));

    OAD_infoSet(&notify, sizeof(notify), NVS_NTF_REQ);
    OAD_infoSet(&address, sizeof(address), NVS_ADDR_INFO);
    OAD_infoSet(&blocks, sizeof(blocks), NVS_LAST_BLOCK);
    OAD_infoSet(&blocks, sizeof(blocks), NVS_BLOCK_COUNT);
    OAD_infoSet(&paused, sizeof(paused), NVS_PAUSE);

    sDownloadInfo.totalBlocks  = 0;
    sDownloadInfo.currentBlock = 0;
    sDownloadInfo.imageID      = 0;

    OADStorageClose();
}

void OAD_abort(void)
{
    logMessage("OAD: abort");
    OAD_close();
}

void OAD_pause(void)
{
    uint32_t imageBlocks = 0;

    OAD_infoGet(&imageBlocks, sizeof(imageBlocks), NVS_BLOCK_COUNT);
    if (imageBlocks != 0)
    {
        uint8_t paused = 1;

        logMessage("OAD: pause");
        OAD_infoSet(&paused, sizeof(paused), NVS_PAUSE);
    }
}

void OAD_resume(void)
{
    uint8_t         paused = 0;
    notifyRequest_t notify;
    uint32_t        currentBlock = 0;
    uint32_t        totalBlocks  = 0;

    OAD_infoSet(&paused, sizeof(paused), NVS_PAUSE);
    OADStorageInit();

    memset(&notify, 0, sizeof(notify));
    OAD_infoGet(&notify, sizeof(notify), NVS_NTF_REQ);
    sDownloadInfo.imageID = notify.imageID;
    OAD_infoGet(&sDownloadInfo.distributorInfo, sizeof(addressInfo_t), NVS_ADDR_INFO);
    OAD_infoGet(&currentBlock, sizeof(currentBlock), NVS_LAST_BLOCK);
    OAD_infoGet(&totalBlocks, sizeof(totalBlocks), NVS_BLOCK_COUNT);

    sDownloadInfo.currentBlock = currentBlock;
    sDownloadInfo.totalBlocks  = totalBlocks;

    if (totalBlocks > 0)
    {
        if (currentBlock > totalBlocks)
        {
            sDownloadInfo.totalBlocks = 0;
            return;
        }

        logMessage("OAD: resume pending %lu/%lu (TODO)",
                   (unsigned long)currentBlock,
                   (unsigned long)totalBlocks);
    }
}

void OAD_processCtrlEvents(appEvent_e event)
{
    if (event == OADRegister)
    {
        sendRegistration();
    }
}

void OAD_open(void)
{
    otInstance *instance = OtInstance_get();
    otError     error;
    bool        coapReady = false;

    logMessage("OAD: open");

    NVOCMP_loadApiPtrsExt(&sNvoctpOADFps);
    if (sNvoctpOADFps.writeItem == NULL || sNvoctpOADFps.readItem == NULL)
    {
        logMessage("OAD: NVOCMP API not available");
    }

    if (sOadQueue == NULL)
    {
        sOadQueue = xQueueCreate(OAD_PROC_QUEUE_MAX_MSG, sizeof(targetQElement_t *));
        if (sOadQueue == NULL)
        {
            logMessage("OAD: queue creation failed");
            return;
        }
        logMessage("OAD: queue created");
    }

    sNtfResource.mUriPath = NTF_URI;
    sNtfResource.mHandler = handleNotify;
    sNtfResource.mContext = instance;

    sFwvResource.mUriPath = FWV_URI;
    sFwvResource.mHandler = handleFirmwareVersion;
    sFwvResource.mContext = instance;

    OtRtosApi_lock();
    error = otCoapStart(instance, OT_DEFAULT_COAP_PORT);
    if (error == OT_ERROR_NONE || error == OT_ERROR_ALREADY)
    {
        otCoapAddResource(instance, &sNtfResource);
        otCoapAddResource(instance, &sFwvResource);
        logMessage("OAD: CoAP resources added");
        coapReady = true;
    }
    else
    {
        logMessage("OAD: otCoapStart failed: %d", (int)error);
    }
    OtRtosApi_unlock();

    if (OADStorageInit() == 0)
    {
        logMessage("OAD: storage init failed at open");
    }

#ifdef OAD_STORAGE_SELFTEST
    OADStorageSelfTest();
#endif
#ifdef OAD_STORAGE_SELFTEST_FINALIZE
    OADStorageSelfTestFinalize();
#endif
#ifdef OAD_STORAGE_SELFTEST_HEADER
    OADStorageSelfTestHeader();
#endif
#ifdef OAD_SELFTEST_NVS
    OADSelftestNvs();
#endif

    if (coapReady)
    {
        sendRegistration();
    }
}
