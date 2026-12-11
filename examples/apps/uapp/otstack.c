#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#include <FreeRTOS.h>
#include <task.h>

#include <openthread/config.h>
#include <openthread/instance.h>
#include <openthread/ip6.h>
#include <openthread/tasklet.h>
#include <openthread/thread.h>

#include "system.h"
#include "otsupport/otrtosapi.h"
#include "otstack.h"
#include "task_config.h"
#include "utils/debug.h"

static otInstance *             sInstance    = NULL;
static OtStack_EventsCallback_t sAppCallback = NULL;

static StackType_t  sOtTaskStack[TASK_CONFIG_OT_TASK_STACK_WORDS];
static StaticTask_t sOtTaskBuffer;

static void handleNetifStateChanged(uint32_t aFlags, void *aContext)
{
    (void)aContext;

    if ((aFlags & OT_CHANGED_THREAD_NETDATA) != 0)
    {
        if (sAppCallback != NULL)
        {
            sAppCallback(OT_STACK_EVENT_NWK_DATA_CHANGED, NULL);
        }
    }

    if ((aFlags & OT_CHANGED_THREAD_ROLE) != 0)
    {
        if (sAppCallback != NULL)
        {
            sAppCallback(OT_STACK_EVENT_DEV_ROLE_CHANGED, NULL);
        }
    }
}

static void OtStack_task(void *pvParameters)
{
    (void)pvParameters;

    logMessage("OT: otSysInit");
    otSysInit(0, NULL);

    logMessage("OT: otInstanceInitSingle");
    sInstance = otInstanceInitSingle();
    assert(sInstance != NULL);

    OtRtosApi_unlock();

    logMessage("OT: processing loop");

    otSysProcessDriversLocked(sInstance, OtRtosApi_lock, OtRtosApi_unlock);
}

void OtStack_taskCreate(void)
{
    OtRtosApi_init();

    if (xTaskCreateStatic(OtStack_task,
                          "OT",
                          TASK_CONFIG_OT_TASK_STACK_WORDS,
                          NULL,
                          TASK_CONFIG_OT_TASK_PRIORITY,
                          sOtTaskStack,
                          &sOtTaskBuffer) == NULL)
    {
        logMessage("OT: task creation failed");
    }
}

void OtStack_registerCallback(OtStack_EventsCallback_t appCB)
{
    sAppCallback = appCB;
}

otInstance *OtInstance_get(void)
{
    return sInstance;
}

bool OtStack_setupInterfaceAndNetwork(void)
{
    bool status = false;

    OtRtosApi_lock();

    if (sInstance != NULL && otIp6SetEnabled(sInstance, true) == OT_ERROR_NONE)
    {
        if (otThreadSetEnabled(sInstance, true) == OT_ERROR_NONE)
        {
            otSetStateChangedCallback(sInstance, handleNetifStateChanged, sInstance);
            status = true;
        }
        else
        {
            otIp6SetEnabled(sInstance, false);
        }
    }

    OtRtosApi_unlock();
    return status;
}

bool OtStack_setupNetwork(void)
{
    bool status = false;

    OtRtosApi_lock();

    if (sInstance != NULL && otIp6IsEnabled(sInstance))
    {
        if (otThreadSetEnabled(sInstance, true) == OT_ERROR_NONE)
        {
            otSetStateChangedCallback(sInstance, handleNetifStateChanged, sInstance);
            status = true;
        }
    }

    OtRtosApi_unlock();
    return status;
}
