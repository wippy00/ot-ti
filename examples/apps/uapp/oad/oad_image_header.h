/******************************************************************************

 @file  oad_image_header.h

 @brief This file contains the image header information, for an "off-chip" solution.

 Note: BIM (the Boot Image Manager) supports two configurations.

  Configuration 1 - is an "on chip solution"
  Configuration 2 - (what this header file supports) is an off chip.

  The off chip solution stores the new image on an external flash, typically a SPI flash.

 Group: WCS, BTS, LPRF
 Target Device: cc13xx_cc26xx

 ******************************************************************************

 Copyright (c) 2017-2023, Texas Instruments Incorporated
 All rights reserved.

 Redistribution and use in source and binary forms, with or without
 modification, are permitted provided that the following conditions
 are met:

 *  Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.

 *  Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in the
    documentation and/or other materials provided with the distribution.

 *  Neither the name of Texas Instruments Incorporated nor the names of
    its contributors may be used to endorse or promote products derived
    from this software without specific prior written permission.

 THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

 ******************************************************************************


 ******************************************************************************/

#ifndef OAD_IMAGE_HEADER_H_
#define OAD_IMAGE_HEADER_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <stdint.h>

#define OAD_SINGLE_APP   1

#ifndef SECURITY
#define SECURITY 1
#endif

#define OAD_IMG_TYPE_PERSISTENT_APP       0
#define OAD_IMG_TYPE_APP                  1
#define OAD_IMG_TYPE_STACK                2
#define OAD_IMG_TYPE_APP_STACK            3
#define OAD_IMG_TYPE_NP                   4
#define OAD_IMG_TYPE_FACTORY              5
#define OAD_IMG_TYPE_BIM                  6
#define OAD_IMG_TYPE_APPSTACKLIB          7
#define OAD_IMG_TYPE_USR_BEGIN            16
#define OAD_IMG_TYPE_USR_END              31
#define OAD_IMG_TYPE_HOST_BEGIN           32
#define OAD_IMG_TYPE_HOST_END             63
#define OAD_IMG_TYPE_RSVD_BEGIN           64
#define OAD_IMG_TYPE_RSVD_END             255

#define OAD_SEG_BOUNDARY                  0x00
#define OAD_SEG_CONTIGUOUS                0x01
#define OAD_SEG_NON_CONTIGUOUS            0x02
#define OAD_SEG_RSVD                      0xFF

#define OAD_WIRELESS_TECH_BLE             0xFFFE
#define OAD_WIRELESS_TECH_TIMAC_SUBG      0xFFFD
#define OAD_WIRELESS_TECH_TIMAC_2_4G      0xFFFB
#define OAD_WIRELESS_TECH_ZIGBEE          0xFFF7
#define OAD_WIRELESS_TECH_RF4CE           0xFFEF
#define OAD_WIRELESS_TECH_THREAD          0xFFDF
#define OAD_WIRELESS_TECH_EASYLINK        0xFFBF

#define OAD_IMG_ID_VAL                    {'C', 'C', '1', '3', 'x', '2', 'R', '1'}

#define OAD_EXTFL_ID_VAL                  {'O', 'A', 'D', ' ', 'N', 'V', 'M', '1'}
#define SOFTWARE_VER                 {'0', '0', '0', '1'}

#define MAX_ONCHIP_FLASH_PAGES       44
#define IMG_DATA_OFFSET              12
#define OAD_IMG_HDR_LEN              44
#define OAD_IMG_ID_LEN               8
#define OAD_SW_VER_LEN               4
#define CRC_OFFSET                   offsetof(img_common_header_t, crc32)
#define BIM_VER_OFFSET               offsetof(img_common_header_t, bimVer)
#define IMG_INFO_OFFSET              offsetof(img_common_header_t, imgCpStat)
#define IMG_COPY_STAT_OFFSET         offsetof(img_common_header_t, imgCpStat)
#define CRC_STAT_OFFSET              offsetof(img_common_header_t, crcStat)
#define IMG_TYPE_OFFSET              offsetof(img_common_header_t, imgType)

#define SEG_LEN_OFFSET               4
#define SEG_HDR_LEN                  12

#define IMG_PAYLOAD_SEG_ID           1
#define IMG_BOUNDARY_SEG_ID          0
#define IMG_NONCOUNT_SEG_ID          2
#define IMG_SECURITY_SEG_ID          3

#define BIM_V1_VER                   0x1
#define BIM_V2_VER                   0x2
#define BIM_V3_VER                   0x3
#define META_VER                     0x1
#define SECURITY_VER                 0x1
#define DEFAULT_STATE                0xFF
#define CRC_VALID                    0xFE
#define CRC_INVALID                  0xFC
#define NEED_COPY                    0xFE
#define COPY_DONE                    0xFC

#define INVALID_ADDR                 0xFFFFFFFF

struct img_common_header  {
    uint8_t   imgID[8];

    uint32_t  crc32;

    uint8_t   bimVer;

    uint8_t   metaVer;

    uint16_t  techType;

    uint8_t   imgCpStat;

    uint8_t   crcStat;

    uint8_t   imgType;

    uint8_t   imgNo;

    uint32_t  imgVld;

    uint32_t  len;

    uint32_t  prgEntry;

    uint8_t   softVer[4];

    uint32_t  imgEndAddr;

    uint16_t  hdrLen;

    uint16_t  rfu;
} __attribute__((packed)) ;

typedef struct img_common_header img_common_header_t;

struct img_seg_payload
{
    uint8_t   segType;

    uint16_t  wirelessTech;

    uint8_t   rfu;

    uint32_t  imgSegLen;

    uint32_t  startAddr;
} __attribute__((packed));

struct img_seg_boundary
{
  uint8_t   segType;
  uint16_t  wirelessTech;
  uint8_t   rfu;
  uint32_t  segTypeNLen;
  uint32_t  stackStartAddr;
  uint32_t  stackEntryAddr;
  uint32_t  ram0StartAddr;
  uint32_t  ram0EndAddr;
} __attribute__((packed));

typedef struct {
  uint8_t  sign_r[32];
  uint8_t  sign_s[32];
} eccSignature_t;

typedef struct __attribute__((packed))
{
    uint8_t         secSignerInfo[8];
    eccSignature_t  eccSign;
} signPld_ECDSA_P256_t;

typedef struct __attribute__((packed))
{
    uint8_t       securityVersion;
    uint32_t      timeStamp;
} securityHdr_t;

struct img_seg_signature
{
    uint8_t   segTypeSecure;
    uint16_t  wirelessTech;
    uint8_t   verifStat;
    uint32_t  secSegLen;
    uint8_t   secVer;
    uint32_t  secTimestamp;
    uint8_t   secSignerInfo[8];
    eccSignature_t  eccSign;
} __attribute__((packed));

union img_seg_any {
    uint8_t segType;
    struct img_seg_signature s;
    struct img_seg_boundary  b;
    struct img_seg_payload   p;
} __attribute__((packed)) ;

struct img_seg_last {
    uint8_t segType;
};

struct img_header_single_app {
    struct img_common_header h;
#if (defined(SECURITY))
    struct img_seg_signature s;
#endif
    struct img_seg_payload   p;
    struct img_seg_last      last;
};

struct oad_image_boundary {
    struct img_common_header h;
    struct img_seg_boundary  b;
    struct img_seg_last      last;
};

#if OAD_SINGLE_APP
extern const struct img_header_single_app oad_image_header;
#endif

typedef struct imgHdr
{
    struct img_common_header fixedHdr;
#if (defined(SECURITY))
    struct img_seg_signature s;
#endif
    struct img_seg_payload   imgPayload;
    struct img_seg_last      last;
} imgHdr_t;

#define _imgHdr oad_image_header
typedef struct img_common_header imgFixedHdr_t;

#if OAD_WITH_BOUNDARY
extern const struct oad_image_boundary oad_image_header;
#endif

#ifdef __cplusplus
}
#endif

#endif
