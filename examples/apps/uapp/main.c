#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <openthread/dataset.h>
#include <openthread/error.h>
#include <openthread/instance.h>
#include <openthread/ip6.h>
#include <openthread/thread.h>

#include "otstack.h"
#include "uapp.h"
#include "oad.h"
#include "otsupport/otrtosapi.h"
#include "utils/debug.h"

void *otPlatCAlloc(size_t aNum, size_t aSize)
{
    return calloc(aNum, aSize);
}

void otPlatFree(void *aPtr)
{
    free(aPtr);
}

static void setNetworkConfiguration(otInstance *aInstance)
{
    otOperationalDataset dataset;
    otError              error;

    memset(&dataset, 0, sizeof(dataset));

    dataset.mActiveTimestamp.mSeconds             = 1;
    dataset.mActiveTimestamp.mTicks               = 0;
    dataset.mActiveTimestamp.mAuthoritative       = false;
    dataset.mComponents.mIsActiveTimestampPresent = true;

    dataset.mChannel                      = 14;
    dataset.mComponents.mIsChannelPresent = true;

    dataset.mPanId                      = (otPanId)0x1234;
    dataset.mComponents.mIsPanIdPresent = true;

    {
        static const uint8_t extPanId[OT_EXT_PAN_ID_SIZE] = {
            0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22,
        };
        memcpy(dataset.mExtendedPanId.m8, extPanId, sizeof(extPanId));
        dataset.mComponents.mIsExtendedPanIdPresent = true;
    }

    {
        static const char networkName[] = "OADDemo";
        memcpy(dataset.mNetworkName.m8, networkName, sizeof(networkName) - 1);
        dataset.mComponents.mIsNetworkNamePresent = true;
    }

    {
        static const uint8_t meshLocalPrefix[OT_MESH_LOCAL_PREFIX_SIZE] = {
            0xfd, 0x30, 0x93, 0xd7, 0x91, 0x54, 0xb7, 0xc2,
        };
        memcpy(dataset.mMeshLocalPrefix.m8, meshLocalPrefix,
               sizeof(meshLocalPrefix));
        dataset.mComponents.mIsMeshLocalPrefixPresent = true;
    }

    {
        static const uint8_t networkKey[OT_NETWORK_KEY_SIZE] = {
            0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
            0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff,
        };
        memcpy(dataset.mNetworkKey.m8, networkKey, sizeof(networkKey));
        dataset.mComponents.mIsNetworkKeyPresent = true;
    }

    {
        static const uint8_t pskc[OT_PSKC_MAX_SIZE] = {
            0x23, 0x74, 0xeb, 0x0f, 0xd5, 0xa8, 0x74, 0x71,
            0x7b, 0xe2, 0x26, 0x42, 0xa9, 0x0a, 0xd8, 0x80,
        };
        memcpy(dataset.mPskc.m8, pskc, sizeof(pskc));
        dataset.mComponents.mIsPskcPresent = true;
    }

    error = otDatasetSetActive(aInstance, &dataset);
    if (error != OT_ERROR_NONE)
    {
        logMessage("APP: otDatasetSetActive failed: %d", (int)error);
    }
    else
    {
        logMessage("APP: dataset set");
    }
}

int app_main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    initUARTDebug();
    logMessage("UAPP: boot (MTD)");

    appQueueInit();

    OtStack_taskCreate();

    OtStack_registerCallback(processOtStackEvents);

    OtRtosApi_lock();
    logMessage("APP: OpenThread instance ready");

    setNetworkConfiguration(OtInstance_get());
    OtRtosApi_unlock();

    if (!OtStack_setupInterfaceAndNetwork())
    {
        logMessage("APP: Thread interface setup failed");
    }
    else
    {
        logMessage("APP: Thread interface up");

        OAD_open();
    }

    OtRtosApi_lock();
    logMessage("APP: initial role: %d", (int)otThreadGetDeviceRole(OtInstance_get()));
    OtRtosApi_unlock();

    while (1)
    {
        appEvent_e event;

        if (app_waitEvent(&event))
        {
            processEvent(event);
        }
    }

    return 0;
}
