/*
 *  Copyright (c) 2017, The OpenThread Authors.
 *  All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions are met:
 *  1. Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *  2. Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in the
 *     documentation and/or other materials provided with the distribution.
 *  3. Neither the name of the copyright holder nor the
 *     names of its contributors may be used to endorse or promote products
 *     derived from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 *  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 *  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 *  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 *  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 *  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *  POSSIBILITY OF SUCH DAMAGE.
 */

/**
 * @file
 *   This file contains definitions for a simple CLI CoAP server and client.
 */

#ifndef CLI_COAP_HPP_
#define CLI_COAP_HPP_

#include "openthread-core-config.h"

#if OPENTHREAD_CONFIG_COAP_API_ENABLE

#define DEFAULT_COAP_HEADER_TOKEN_LEN 2
#define FORMAT_COAP_CODE(code) ((((code >> 5) & 0x7) * 100) + (code & 0x1f))
#ifndef OAD_BLOCK_SIZE
#define OAD_BLOCK_SIZE 512

#define IMG_URI "oad/img"   // Distributor Exposed
#define REG_URI "oad/reg"   // Distributor Exposed
#define NTF_URI "oad/ntf"   // Target Exposed
#define FWV_URI "oad/fwv"   // Target Exposed

#endif

#include <openthread/coap.h>

#include "cli/cli_utils.hpp"

namespace ot {
namespace Cli {

/**
 * Implements the CLI CoAP server and client.
 */
class Coap : private Utils
{
public:
    /**
     * Constructor
     *
     * @param[in]  aInstance            The OpenThread Instance.
     * @param[in]  aOutputImplementer   An `OutputImplementer`.
     */
    Coap(otInstance *aInstance, OutputImplementer &aOutputImplementer);

    /**
     * Processes a CLI sub-command.
     *
     * @param[in]  aArgs     An array of command line arguments.
     *
     * @retval OT_ERROR_NONE              Successfully executed the CLI command.
     * @retval OT_ERROR_PENDING           The CLI command was successfully started but final result is pending.
     * @retval OT_ERROR_INVALID_COMMAND   Invalid or unknown CLI command.
     * @retval OT_ERROR_INVALID_ARGS      Invalid arguments.
     * @retval ...                        Error during execution of the CLI command.
     */
    otError Process(Arg aArgs[]);

private:

//=== OAD Implementation ================================================================================
    otCoapResource regResource;
    otCoapResource imgResource;
    char* imageBuffer = nullptr;
    uint32_t imageLength = 0;

    typedef struct __attribute__((packed))
    {
        otIp6Address    ipAddress;
        char            version[16] = {0};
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
        uint8_t   imageID[8];
        uint8_t   bimVersion;
        uint8_t   metaVersion;
        uint32_t   crc32;
        uint8_t   imageType;
        uint8_t   imageNumber;
        uint32_t  length;
        uint8_t   softwareVersion[4];
    } oadImagePayload_t;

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

    void FillPayload(char *buffer, oadImagePayload_t *payload);
    otError SendAck(otMessage *message, const otMessageInfo *info);
    otError StartOadDistributor();
    otError LoadOadImage(const char* filename);
    otError VerifyImage();
    otError NotifyTargets();
    static void NotifyRequestCallback(void *context, otMessage *message, const otMessageInfo *info, otError result);
    void NotifyRequestCallback(otMessage *message, const otMessageInfo *info, otError result);
    static void HandleRegistrationRequest(void *context, otMessage *message, const otMessageInfo *info);
    void HandleRegistrationRequest(otMessage *message, const otMessageInfo *info);
    void SendFirmwareRequest(otIp6Address destAddress);
    static void FirmwareRequestCallback(void *context, otMessage *message, const otMessageInfo *messageInfo, otError result);
    void FirmwareRequestCallback(otMessage *message, const otMessageInfo *messageInfo, otError result);
    static void HandleImageRequest(void *context, otMessage *message, const otMessageInfo *info);
    void HandleImageRequest(otMessage *message, const otMessageInfo *info);
    void SendImageBlock(otMessage *request, imgBlockRequest_t blockRequest, const otMessageInfo *info);
//=======================================================================================================
    static constexpr uint16_t kMaxUriLength  = 32;
    static constexpr uint16_t kMaxBufferSize = 16;

    using Command = CommandEntry<Coap>;

#if OPENTHREAD_CONFIG_COAP_BLOCKWISE_TRANSFER_ENABLE
    enum BlockType : uint8_t{
        kBlockType1,
        kBlockType2,
    };
#endif

    template <CommandId kCommandId> otError Process(Arg aArgs[]);

#if OPENTHREAD_CONFIG_COAP_OBSERVE_API_ENABLE
    otError CancelResourceSubscription(void);
    void    CancelSubscriber(void);
#endif

    void PrintPayload(otMessage *aMessage);

#if OPENTHREAD_CONFIG_COAP_OBSERVE_API_ENABLE
    otError ProcessRequest(Arg aArgs[], otCoapCode aCoapCode, bool aCoapObserve = false);
#else
    otError        ProcessRequest(Arg aArgs[], otCoapCode aCoapCode);
#endif

    static void HandleRequest(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo);
    void        HandleRequest(otMessage *aMessage, const otMessageInfo *aMessageInfo);

#if OPENTHREAD_CONFIG_COAP_OBSERVE_API_ENABLE
    static void HandleNotificationResponse(void                *aContext,
                                           otMessage           *aMessage,
                                           const otMessageInfo *aMessageInfo,
                                           otError              aError);
    void        HandleNotificationResponse(otMessage *aMessage, const otMessageInfo *aMessageInfo, otError aError);
#endif

    static void HandleResponse(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo, otError aError);
    void        HandleResponse(otMessage *aMessage, const otMessageInfo *aMessageInfo, otError aError);

#if OPENTHREAD_CONFIG_COAP_BLOCKWISE_TRANSFER_ENABLE

    static otError BlockwiseReceiveHook(void          *aContext,
                                        const uint8_t *aBlock,
                                        uint32_t       aPosition,
                                        uint16_t       aBlockLength,
                                        bool           aMore,
                                        uint32_t       aTotalLength);
    otError        BlockwiseReceiveHook(const uint8_t *aBlock,
                                        uint32_t       aPosition,
                                        uint16_t       aBlockLength,
                                        bool           aMore,
                                        uint32_t       aTotalLength);
    static otError BlockwiseTransmitHook(void     *aContext,
                                         uint8_t  *aBlock,
                                         uint32_t  aPosition,
                                         uint16_t *aBlockLength,
                                         bool     *aMore);
    otError        BlockwiseTransmitHook(uint8_t *aBlock, uint32_t aPosition, uint16_t *aBlockLength, bool *aMore);
#endif

    const otCoapTxParameters *GetRequestTxParameters(void) const
    {
        return mUseDefaultRequestTxParameters ? nullptr : &mRequestTxParameters;
    }

    const otCoapTxParameters *GetResponseTxParameters(void) const
    {
        return mUseDefaultResponseTxParameters ? nullptr : &mResponseTxParameters;
    }

    bool mUseDefaultRequestTxParameters;
    bool mUseDefaultResponseTxParameters;

    otCoapTxParameters mRequestTxParameters;
    otCoapTxParameters mResponseTxParameters;

#if OPENTHREAD_CONFIG_COAP_BLOCKWISE_TRANSFER_ENABLE
    otCoapBlockwiseResource mResource;
#else
    otCoapResource mResource;
#endif
#if OPENTHREAD_CONFIG_COAP_OBSERVE_API_ENABLE
    otIp6Address mRequestAddr;
    otSockAddr   mSubscriberSock;
    char         mRequestUri[kMaxUriLength];
    uint8_t      mRequestToken[OT_COAP_MAX_TOKEN_LENGTH];
    uint8_t      mSubscriberToken[OT_COAP_MAX_TOKEN_LENGTH];
#endif
    char mUriPath[kMaxUriLength];
    char mResourceContent[kMaxBufferSize];
#if OPENTHREAD_CONFIG_COAP_OBSERVE_API_ENABLE
    uint32_t mObserveSerial;
    uint8_t  mRequestTokenLength;
    uint8_t  mSubscriberTokenLength;
    bool     mSubscriberConfirmableNotifications;
#endif
#if OPENTHREAD_CONFIG_COAP_BLOCKWISE_TRANSFER_ENABLE
    uint32_t mBlockCount;
#endif
};

} // namespace Cli
} // namespace ot

#endif // OPENTHREAD_CONFIG_COAP_API_ENABLE

#endif // CLI_COAP_HPP_
