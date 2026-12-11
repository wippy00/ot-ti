#ifndef OAD_CONFIG_H
#define OAD_CONFIG_H

#define IMG_URI "oad/img"
#define REG_URI "oad/reg"
#define NTF_URI "oad/ntf"
#define FWV_URI "oad/fwv"

#define DEFAULT_COAP_HEADER_TOKEN_LEN 2

#ifndef OAD_BLOCK_SIZE
#define OAD_BLOCK_SIZE 512
#endif

#define NV_OAD_ID    0x0001

#define NVS_NTF_REQ     0
#define NVS_ADDR_INFO   1
#define NVS_LAST_BLOCK  2
#define NVS_BLOCK_COUNT 3
#define NVS_PAUSE       4

#define MCUBOOT_BASE       0x00000000
#define PRIMARY_HDR_BASE   0x00006000
#define MCUBOOT_HEADER_SIZE 0x00000400

#define PRIMARY_SLOT_BASE  0x00006400
#define PRIMARY_APP_SIZE   0x00079C00
#define PRIMARY_SLOT_SIZE  0x0007A000

#define SECONDARY_BASE     0x00080000
#define SECONDARY_SIZE     0x0007A000

#define TI_OAD_HEADER_SIZE       0x0000008E
#define TI_OAD_HEADER_AREA_SIZE  0x000000A8

#define OAD_IMAGE_ID_BYTES { 'U', 'A', 'P', 'P', '0', '0', '0', '1' }

#endif
