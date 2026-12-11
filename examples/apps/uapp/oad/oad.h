#ifndef OAD_H
#define OAD_H

#include <stdint.h>
#include <stdbool.h>

#include <openthread/config.h>
#include <openthread-core-config.h>
#include <openthread/tasklet.h>
#include <openthread/thread.h>
#include <openthread/coap.h>
#include <openthread/platform/logging.h>
#include <openthread/dataset.h>

#include "oad_config.h"
#include "oad_storage.h"
#include "uapp.h"

typedef enum
{
    Downloading,
    Aborted,
    Paused,
    Waiting
} oadStatus_e;

typedef enum
{
    NotifyReq,
    FirmwareReq,
    ImageBlockReq,
    DownloadResume,
    DownloadComplete
} oadEvent_e;

typedef struct __attribute__((packed))
{
    otIp6Address address;
    uint16_t     port;
} addressInfo_t;

typedef struct __attribute__((packed))
{
    uint8_t         imageID;
    uint32_t        totalBlocks;
    uint32_t        currentBlock;
    addressInfo_t   distributorInfo;
} downloadInfo_t;

struct targetQElement
{
    oadEvent_e      event;
    uint16_t        length;
    uint8_t        *message;
    otMessage      *responseMessage;
    addressInfo_t   messageInfo;
};

typedef struct targetQElement targetQElement_t;

typedef struct __attribute__((packed))
{
    otIp6Address    ipAddress;
    char            version[16];
    uint8_t         imageID[8];
    uint8_t         platformType;
} regMessage_t;

typedef struct __attribute__((packed))
{
    uint8_t     imageID;
    uint32_t    blockNumber;
    uint16_t    blockCount;
} imgBlockRequest_t;

typedef struct __attribute__((packed))
{
    uint8_t     imageID;
    uint16_t    blockNumber;
    uint8_t     data[OAD_BLOCK_SIZE];
} imgBlockResponse_t;

typedef struct __attribute__((packed))
{
    uint8_t             imageID;
    oadImagePayload_t   imageHeader;
} notifyRequest_t;

typedef struct __attribute__((packed))
{
    uint8_t imageID;
    uint8_t status;
} notifyResponse_t;

void OAD_open(void);

void OAD_close(void);

void OAD_abort(void);

void OAD_pause(void);

void OAD_resume(void);

void OAD_processQueue(void);

void OAD_processCtrlEvents(appEvent_e event);

uint8_t OAD_infoSet(void* p, uint16_t length, uint8_t index);

uint8_t OAD_infoGet(void* p, uint16_t length, uint8_t index);

uint8_t enqueMessage(oadEvent_e event, void *context, otMessage *message, const otMessageInfo *messageInfo, otMessage *responseMessage);

void sendResponse(targetQElement_t *element, uint8_t *data, uint16_t length);

void sendRequest(targetQElement_t *element, otCoapType type, otCoapCode code, const char* uri, otCoapResponseHandler handler);

#endif
