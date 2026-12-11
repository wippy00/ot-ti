#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include <FreeRTOS.h>
#include <task.h>

#include <ti/drivers/dpl/HwiP.h>

#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/flash.h)
#include DeviceFamily_constructPath(driverlib/vims.h)
#include DeviceFamily_constructPath(driverlib/sys_ctrl.h)

#include "oad_config.h"
#include "oad_image_header.h"
#include "oad_storage.h"
#include "utils/debug.h"

typedef struct __attribute__((packed))
{
    uint32_t ih_magic;
    uint32_t ih_load_addr;
    uint16_t ih_hdr_size;
    uint16_t ih_protect_tlv_size;
    uint32_t ih_img_size;
    uint32_t ih_flags;
    uint8_t  ih_ver_major;
    uint8_t  ih_ver_minor;
    uint16_t ih_ver_revision;
    uint32_t ih_ver_build_num;
    uint32_t pad1;
} mcubootImageHeader_t;

typedef char mcubootImageHeaderSizeCheck[
    (sizeof(mcubootImageHeader_t) == 32U) ? 1 : -1];

#define MCUBOOT_IMAGE_MAGIC       0x96F3B83DUL
#define MAX_FLASH_WRITE_INCREMENT 8U

#define MCUBOOT_MAGIC_SIZE          16U
#define MCUBOOT_MAGIC_FROM_END      16U
#define MCUBOOT_SWAP_INFO_FROM_END  40U

static const uint8_t sMcubootMagic[MCUBOOT_MAGIC_SIZE] = {
    0x77, 0xc2, 0x95, 0xf3,
    0x60, 0xd2, 0xef, 0x7f,
    0x35, 0x52, 0x50, 0x0f,
    0x2c, 0xb6, 0x79, 0x80
};

static const uint8_t sExpectedImageID[8] = OAD_IMAGE_ID_BYTES;

static uint8_t  sWriteBuffer[OAD_BLOCK_SIZE];
static uint32_t sExpectedStreamLength;
static bool     sSlotErased;

static uint32_t disableFlashCache(void)
{
    uint32_t mode = VIMSModeGet(VIMS_BASE);

    VIMSLineBufDisable(VIMS_BASE);

    if (mode != VIMS_MODE_DISABLED)
    {
        VIMSModeSet(VIMS_BASE, VIMS_MODE_DISABLED);
        while (VIMSModeGet(VIMS_BASE) != VIMS_MODE_DISABLED)
        {
        }
    }

    return mode;
}

static void restoreFlashCache(uint32_t mode)
{
    if (mode != VIMS_MODE_DISABLED)
    {
        VIMSModeSet(VIMS_BASE, VIMS_MODE_ENABLED);
    }

    VIMSLineBufEnable(VIMS_BASE);
}

uint8_t OADStorageInit(void)
{
    uint32_t flashSize  = FlashSizeGet();
    uint32_t sectorSize = FlashSectorSizeGet();

    logMessage("OAD: storage init: flash=%lu B sector=%lu B secondary=0x%08lX+0x%lX",
               (unsigned long)flashSize,
               (unsigned long)sectorSize,
               (unsigned long)SECONDARY_BASE,
               (unsigned long)SECONDARY_SIZE);

    if (sectorSize == 0U)
    {
        logMessage("OAD: invalid flash sector size");
        return 0;
    }

    if ((SECONDARY_BASE + SECONDARY_SIZE) > flashSize)
    {
        logMessage("OAD: secondary slot outside internal flash");
        return 0;
    }

    if ((SECONDARY_SIZE % sectorSize) != 0U)
    {
        logMessage("OAD: secondary slot is not sector aligned");
        return 0;
    }

    sSlotErased          = false;
    sExpectedStreamLength = 0U;
    return 1;
}

void OADStorageClose(void)
{
    sSlotErased = false;
}

storageStatus_e OADStorageEraseSlot(void)
{
    uint32_t sectorSize = FlashSectorSizeGet();
    uint32_t address;
    uint32_t status = FAPI_STATUS_SUCCESS;
    uint32_t mode;

    if (sectorSize == 0U || (SECONDARY_SIZE % sectorSize) != 0U)
    {
        return FlashError;
    }

    logMessage("OAD: erase secondary slot 0x%08lX-0x%08lX (%lu B)",
               (unsigned long)SECONDARY_BASE,
               (unsigned long)(SECONDARY_BASE + SECONDARY_SIZE - 1U),
               (unsigned long)SECONDARY_SIZE);

    vTaskSuspendAll();
    mode = disableFlashCache();

    for (address = SECONDARY_BASE;
         address < (SECONDARY_BASE + SECONDARY_SIZE);
         address += sectorSize)
    {
        uintptr_t key = HwiP_disable();

        status = FlashSectorErase(address);
        HwiP_restore(key);

        if (status != FAPI_STATUS_SUCCESS)
        {
            break;
        }
    }

    restoreFlashCache(mode);
    (void)xTaskResumeAll();

    if (status != FAPI_STATUS_SUCCESS)
    {
        logMessage("OAD: erase failed at 0x%08lX (status=%lu)",
                   (unsigned long)address,
                   (unsigned long)status);
        return FlashError;
    }

    sSlotErased = true;
    logMessage("OAD: secondary slot erased");
    return Success;
}

storageStatus_e OADStorageErasePage(uint32_t page)
{
    uint32_t sectorSize = FlashSectorSizeGet();
    uint32_t address;
    uint32_t status;
    uint32_t mode;

    if (sectorSize == 0U)
    {
        return FlashError;
    }

    if (page >= (SECONDARY_SIZE / sectorSize))
    {
        return Reject;
    }

    address = SECONDARY_BASE + (page * sectorSize);

    vTaskSuspendAll();
    mode = disableFlashCache();
    {
        uintptr_t key = HwiP_disable();

        status = FlashSectorErase(address);
        HwiP_restore(key);
    }
    restoreFlashCache(mode);
    (void)xTaskResumeAll();

    return (status == FAPI_STATUS_SUCCESS) ? Success : FlashError;
}

uint32_t isValidNewImage(oadImagePayload_t *data)
{
    uint32_t blocks;
    uint32_t mcubootBytes;

    if (data == NULL)
    {
        return 0U;
    }

    if (memcmp(data->imageID, sExpectedImageID, sizeof(sExpectedImageID)) != 0)
    {
        logMessage("OAD: wrong image ID");
        return 0U;
    }

    if (data->imageType != OAD_IMG_TYPE_APP)
    {
        logMessage("OAD: unsupported image type %u", (unsigned int)data->imageType);
        return 0U;
    }

    if (data->length <= TI_OAD_HEADER_AREA_SIZE)
    {
        logMessage("OAD: image too short (%lu B)", (unsigned long)data->length);
        return 0U;
    }

    mcubootBytes = data->length - TI_OAD_HEADER_AREA_SIZE;

    if (mcubootBytes > (SECONDARY_SIZE + (OAD_BLOCK_SIZE - 1U)))
    {
        logMessage("OAD: image too big (%lu B > %lu B)",
                   (unsigned long)mcubootBytes,
                   (unsigned long)SECONDARY_SIZE);
        return 0U;
    }

    if (mcubootBytes < MCUBOOT_HEADER_SIZE)
    {
        logMessage("OAD: MCUboot image too short (%lu B)", (unsigned long)mcubootBytes);
        return 0U;
    }

    blocks = (data->length + OAD_BLOCK_SIZE - 1U) / OAD_BLOCK_SIZE;
    if (blocks == 0U)
    {
        return 0U;
    }

    logMessage("OAD: image accepted: ID=%.8s type=%u length=%lu blocks=%lu",
               (const char *)data->imageID,
               (unsigned int)data->imageType,
               (unsigned long)data->length,
               (unsigned long)blocks);

    sExpectedStreamLength = data->length;
    return blocks;
}

uint8_t storageWriteBlock(uint32_t blockNumber, uint8_t *data, uint16_t length)
{
    uint32_t streamOffset;
    uint32_t srcOffset;
    uint32_t dstOffset;
    uint32_t writeLength;
    uint32_t programLength;
    uint32_t offset;
    uint32_t status = FAPI_STATUS_SUCCESS;
    uint32_t mode;

    if (data == NULL || length == 0U || length > OAD_BLOCK_SIZE)
    {
        return Fail;
    }

    if (blockNumber == 0U)
    {
        imgHdr_t header;

        if (length < sizeof(header))
        {
            logMessage("OAD: first block too short for TI header");
            return Reject;
        }

        memcpy(&header, data, sizeof(header));

        if (memcmp(header.fixedHdr.imgID, sExpectedImageID,
                   sizeof(sExpectedImageID)) != 0)
        {
            logMessage("OAD: invalid TI image ID");
            return Reject;
        }

        if (header.fixedHdr.imgType < OAD_IMG_TYPE_APP ||
            header.fixedHdr.imgType > OAD_IMG_TYPE_APPSTACKLIB)
        {
            logMessage("OAD: invalid TI image type %u",
                       (unsigned int)header.fixedHdr.imgType);
            return Reject;
        }

        if (header.fixedHdr.techType != OAD_WIRELESS_TECH_THREAD)
        {
            logMessage("OAD: invalid TI tech type 0x%04x",
                       (unsigned int)header.fixedHdr.techType);
            return Reject;
        }

        if (header.fixedHdr.bimVer != BIM_V3_VER ||
            header.fixedHdr.metaVer != META_VER)
        {
            logMessage("OAD: incompatible TI header versions B:%u M:%u",
                       (unsigned int)header.fixedHdr.bimVer,
                       (unsigned int)header.fixedHdr.metaVer);
            return Reject;
        }
    }

    if (!sSlotErased)
    {
        logMessage("OAD: write before slot erase");
        return Fail;
    }

    streamOffset = blockNumber * (uint32_t)OAD_BLOCK_SIZE;

    if (streamOffset >= TI_OAD_HEADER_AREA_SIZE)
    {
        srcOffset = 0U;
        dstOffset = streamOffset - TI_OAD_HEADER_AREA_SIZE;
    }
    else if ((streamOffset + (uint32_t)length) <= TI_OAD_HEADER_AREA_SIZE)
    {
        return Success;
    }
    else
    {
        srcOffset = TI_OAD_HEADER_AREA_SIZE - streamOffset;
        dstOffset = 0U;
    }

    if (dstOffset >= SECONDARY_SIZE)
    {
        return Success;
    }

    writeLength = (uint32_t)length - srcOffset;

    if ((dstOffset + writeLength) > SECONDARY_SIZE)
    {
        writeLength = SECONDARY_SIZE - dstOffset;
    }

    if (writeLength == 0U)
    {
        return Success;
    }

    memcpy(sWriteBuffer, data + srcOffset, writeLength);

    programLength = (writeLength + (MAX_FLASH_WRITE_INCREMENT - 1U)) &
                    ~(MAX_FLASH_WRITE_INCREMENT - 1U);

    if (programLength > sizeof(sWriteBuffer))
    {
        programLength = (uint32_t)sizeof(sWriteBuffer);
    }

    if (programLength > writeLength)
    {
        memset(sWriteBuffer + writeLength, 0xFF, programLength - writeLength);
    }

    vTaskSuspendAll();
    mode = disableFlashCache();

    for (offset = 0U; offset < programLength; offset += MAX_FLASH_WRITE_INCREMENT)
    {
        uintptr_t key = HwiP_disable();

        status = FlashProgram(sWriteBuffer + offset,
                              SECONDARY_BASE + dstOffset + offset,
                              MAX_FLASH_WRITE_INCREMENT);
        HwiP_restore(key);

        if (status != FAPI_STATUS_SUCCESS)
        {
            break;
        }
    }

    restoreFlashCache(mode);
    (void)xTaskResumeAll();

    if (status != FAPI_STATUS_SUCCESS)
    {
        logMessage("OAD: write failed block %lu at 0x%08lX (status=%lu)",
                   (unsigned long)blockNumber,
                   (unsigned long)(SECONDARY_BASE + dstOffset + offset),
                   (unsigned long)status);
        return FlashError;
    }

    if ((blockNumber % 32U) == 0U)
    {
        logMessage("OAD: block %lu written (%lu B at 0x%08lX)",
                   (unsigned long)blockNumber,
                   (unsigned long)writeLength,
                   (unsigned long)(SECONDARY_BASE + dstOffset));
    }

    return Success;
}

static storageStatus_e writeMcubootSwapTrailer(void)
{
    uint8_t  magic[MCUBOOT_MAGIC_SIZE];
    uint8_t  swapInfo[MAX_FLASH_WRITE_INCREMENT];
    uint32_t status = FAPI_STATUS_SUCCESS;
    uint32_t i;
    uint32_t mode;

    memcpy(magic, sMcubootMagic, sizeof(magic));
    memset(swapInfo, 0xFF, sizeof(swapInfo));
    swapInfo[0] = 0x02;

    vTaskSuspendAll();
    mode = disableFlashCache();

    for (i = 0U; i < MCUBOOT_MAGIC_SIZE; i += MAX_FLASH_WRITE_INCREMENT)
    {
        uintptr_t key = HwiP_disable();

        status = FlashProgram(
            magic + i,
            SECONDARY_BASE + SECONDARY_SIZE - MCUBOOT_MAGIC_FROM_END + i,
            MAX_FLASH_WRITE_INCREMENT);
        HwiP_restore(key);

        if (status != FAPI_STATUS_SUCCESS)
        {
            break;
        }
    }

    if (status == FAPI_STATUS_SUCCESS)
    {
        uintptr_t key = HwiP_disable();

        status = FlashProgram(
            swapInfo,
            SECONDARY_BASE + SECONDARY_SIZE - MCUBOOT_SWAP_INFO_FROM_END,
            MAX_FLASH_WRITE_INCREMENT);
        HwiP_restore(key);
    }

    restoreFlashCache(mode);
    (void)xTaskResumeAll();

    return (status == FAPI_STATUS_SUCCESS) ? Success : FlashError;
}

storageStatus_e OADStorage_imageFinalize(void)
{
    const volatile mcubootImageHeader_t *header =
        (const volatile mcubootImageHeader_t *)SECONDARY_BASE;
    uint32_t imageEnd;

    if (!sSlotErased)
    {
        return Fail;
    }

    logMessage("OAD: finalize: magic=0x%08lX hdr=%u img=%lu flags=0x%08lX",
               (unsigned long)header->ih_magic,
               (unsigned int)header->ih_hdr_size,
               (unsigned long)header->ih_img_size,
               (unsigned long)header->ih_flags);

    if (header->ih_magic != MCUBOOT_IMAGE_MAGIC)
    {
        logMessage("OAD: invalid MCUboot magic");
        return Fail;
    }

    if (header->ih_hdr_size != MCUBOOT_HEADER_SIZE)
    {
        logMessage("OAD: unexpected MCUboot header size %u (expected %u)",
                   (unsigned int)header->ih_hdr_size,
                   (unsigned int)MCUBOOT_HEADER_SIZE);
        return Fail;
    }

    if (header->ih_img_size == 0U || header->ih_img_size > SECONDARY_SIZE)
    {
        logMessage("OAD: invalid MCUboot image size %lu",
                   (unsigned long)header->ih_img_size);
        return Fail;
    }

    imageEnd = (uint32_t)header->ih_hdr_size + header->ih_img_size;

    if (imageEnd > SECONDARY_SIZE)
    {
        logMessage("OAD: MCUboot image end 0x%08lX beyond secondary slot",
                   (unsigned long)imageEnd);
        return Fail;
    }

    if (sExpectedStreamLength != 0U && imageEnd > sExpectedStreamLength)
    {
        logMessage("OAD: MCUboot image end %lu > OAD stream length %lu",
                   (unsigned long)imageEnd,
                   (unsigned long)sExpectedStreamLength);
        return Fail;
    }

    if (writeMcubootSwapTrailer() != Success)
    {
        logMessage("OAD: failed to write MCUboot swap trailer");
        return FlashError;
    }

    logMessage("OAD: MCUboot swap trailer written");
    logMessage("OAD: MCUboot image valid (app=%lu B); overwrite on reboot",
               (unsigned long)header->ih_img_size);

    return Success;
}

#ifdef OAD_STORAGE_SELFTEST
void OADStorageSelfTest(void)
{
    uint8_t        buffer[OAD_BLOCK_SIZE];
    const uint8_t *flash = (const uint8_t *)SECONDARY_BASE;
    uint32_t       i;
    bool           ok = true;

    logMessage("OAD: selftest start");

    for (i = 0U; i < sizeof(buffer); i++)
    {
        buffer[i] = (uint8_t)((i * 3U) + 1U);
    }

    if (OADStorageInit() == 0)
    {
        logMessage("OAD: selftest FAIL init");
        return;
    }

    if (OADStorageEraseSlot() != Success)
    {
        logMessage("OAD: selftest FAIL erase");
        return;
    }

    if (storageWriteBlock(0U, buffer, OAD_BLOCK_SIZE) != Success)
    {
        logMessage("OAD: selftest FAIL write");
        return;
    }

    for (i = 0U; i < (OAD_BLOCK_SIZE - TI_OAD_HEADER_AREA_SIZE); i++)
    {
        if (flash[i] != buffer[TI_OAD_HEADER_AREA_SIZE + i])
        {
            ok = false;
            break;
        }
    }

    logMessage("OAD: selftest %s (first=0x%02x last=0x%02x)",
               ok ? "OK" : "FAIL",
               (unsigned int)flash[0],
               (unsigned int)flash[OAD_BLOCK_SIZE - TI_OAD_HEADER_AREA_SIZE - 1U]);
}
#endif

#ifdef OAD_STORAGE_SELFTEST_FINALIZE
void OADStorageSelfTestFinalize(void)
{
    storageStatus_e status;

    logMessage("OAD: selftest finalize start");

    sSlotErased           = true;
    sExpectedStreamLength = 0U;

    status = OADStorage_imageFinalize();
    logMessage("OAD: selftest finalize status=%d", (int)status);

    if (status == Success)
    {
        logMessage("OAD: selftest finalize OK; rebooting");
        vTaskDelay(pdMS_TO_TICKS(100));
        SysCtrlSystemReset();
    }
}
#endif

#ifdef OAD_STORAGE_SELFTEST_HEADER
static void testHeaderCase(const char *name, imgHdr_t *header,
                           storageStatus_e expected, int *failures)
{
    uint8_t        block[OAD_BLOCK_SIZE];
    storageStatus_e status;

    memset(block, 0, sizeof(block));
    memcpy(block, header, sizeof(*header));

    status = storageWriteBlock(0U, block, OAD_BLOCK_SIZE);
    logMessage("OAD: selftest header %s -> %d (atteso %d)",
               name, (int)status, (int)expected);

    if (status != expected)
    {
        (*failures)++;
    }
}

void OADStorageSelfTestHeader(void)
{
    imgHdr_t header;
    int      failures = 0;
    uint8_t  savedId0;

    logMessage("OAD: selftest header start");

    if (OADStorageEraseSlot() != Success)
    {
        logMessage("OAD: selftest header FAIL erase");
        return;
    }

    memset(&header, 0, sizeof(header));
    memcpy(header.fixedHdr.imgID, sExpectedImageID, sizeof(sExpectedImageID));
    header.fixedHdr.imgType  = OAD_IMG_TYPE_APP;
    header.fixedHdr.techType = OAD_WIRELESS_TECH_THREAD;
    header.fixedHdr.bimVer   = BIM_V3_VER;
    header.fixedHdr.metaVer  = META_VER;

    testHeaderCase("valid", &header, Success, &failures);

    savedId0 = header.fixedHdr.imgID[0];
    header.fixedHdr.imgID[0] ^= 0xFFU;
    testHeaderCase("bad_id", &header, Reject, &failures);
    header.fixedHdr.imgID[0] = savedId0;

    header.fixedHdr.imgType = OAD_IMG_TYPE_PERSISTENT_APP;
    testHeaderCase("bad_type", &header, Reject, &failures);
    header.fixedHdr.imgType = OAD_IMG_TYPE_APP;

    header.fixedHdr.techType = 0U;
    testHeaderCase("bad_tech", &header, Reject, &failures);
    header.fixedHdr.techType = OAD_WIRELESS_TECH_THREAD;

    header.fixedHdr.bimVer = 0U;
    testHeaderCase("bad_bim", &header, Reject, &failures);
    header.fixedHdr.bimVer = BIM_V3_VER;

    header.fixedHdr.metaVer = 0U;
    testHeaderCase("bad_meta", &header, Reject, &failures);
    header.fixedHdr.metaVer = META_VER;

    logMessage("OAD: selftest header %s (%d failures)",
               (failures == 0) ? "PASS" : "FAIL", failures);

    (void)OADStorageEraseSlot();
}
#endif
