#ifndef OAD_STORAGE_H
#define OAD_STORAGE_H

#include <stdint.h>
#include <stdbool.h>

#include <oad_image_header.h>

typedef struct __attribute__((packed))
{
    uint8_t  imageID[8];
    uint8_t  bimVersion;
    uint8_t  metaVersion;
    uint32_t crc32;
    uint8_t  imageType;
    uint8_t  imageNumber;
    uint32_t length;
    uint8_t  softwareVersion[4];
} oadImagePayload_t;

typedef enum
{
    Success,
    Fail,
    CrcError,
    FlashError,
    Abort,
    Reject
} storageStatus_e;

uint8_t  OADStorageInit(void);
void     OADStorageClose(void);
storageStatus_e OADStorageEraseSlot(void);
#ifdef OAD_STORAGE_SELFTEST
void OADStorageSelfTest(void);
#endif
#ifdef OAD_STORAGE_SELFTEST_FINALIZE
void OADStorageSelfTestFinalize(void);
#endif
#ifdef OAD_STORAGE_SELFTEST_HEADER
void OADStorageSelfTestHeader(void);
#endif
storageStatus_e OADStorageErasePage(uint32_t page);
storageStatus_e OADStorage_imageFinalize(void);
uint32_t isValidNewImage(oadImagePayload_t *data);
uint8_t  storageWriteBlock(uint32_t blockNumber, uint8_t *data, uint16_t length);

#endif
