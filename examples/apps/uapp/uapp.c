#include <stddef.h>

#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>

#include <openthread/thread.h>

#include <ti/drivers/GPIO.h>
#include "ti_drivers_config.h"

#include "uapp.h"
#include "oad.h"
#include "otstack.h"
#include "otsupport/otrtosapi.h"
#include "utils/debug.h"

#define APP_QUEUE_LENGTH 11

static QueueHandle_t sAppQueue = NULL;

void appQueueInit(void)
{
    sAppQueue = xQueueCreate(APP_QUEUE_LENGTH, sizeof(appEvent_e));
    if (sAppQueue == NULL)
    {
        logMessage("APP: queue creation failed");
    }
}

bool app_waitEvent(appEvent_e *event)
{
    if (sAppQueue == NULL)
    {
        return false;
    }

    return (xQueueReceive(sAppQueue, event, portMAX_DELAY) == pdPASS);
}

void app_postEvt(appEvent_e event)
{
    if (sAppQueue == NULL)
    {
        return;
    }

    if (xQueueSend(sAppQueue, &event, 0) != pdPASS)
    {
        logMessage("APP: event queue full");
    }
}

void processOtStackEvents(uint8_t event, void *aContext)
{
    (void)aContext;

    switch (event)
    {
        case OT_STACK_EVENT_NWK_JOINED:
            app_postEvt(NetworkJoined);
            break;

        case OT_STACK_EVENT_NWK_JOINED_FAILURE:
            app_postEvt(NetworkJoinFailed);
            break;

        case OT_STACK_EVENT_NWK_DATA_CHANGED:
            app_postEvt(NetworkSetup);
            break;

        case OT_STACK_EVENT_DEV_ROLE_CHANGED:
            app_postEvt(DeviceRoleChanged);
            break;

        default:
            break;
    }
}

void processEvent(appEvent_e event)
{
    switch (event)
    {
        case NetworkSetup:
        {
            logMessage("APP: network data changed");
            GPIO_write(CONFIG_GPIO_GLED, CONFIG_GPIO_LED_ON);
            GPIO_write(CONFIG_GPIO_RLED, CONFIG_GPIO_LED_OFF);

            break;
        }

        case NetworkJoined:
        {
            logMessage("APP: joined network");
            break;
        }

        case NetworkJoinFailed:
        {
            logMessage("APP: join failed");
            break;
        }

        case DeviceRoleChanged:
        {
            otDeviceRole role;

            OtRtosApi_lock();
            role = otThreadGetDeviceRole(OtInstance_get());
            OtRtosApi_unlock();

            logMessage("APP: role changed: %d", (int)role);

            if (role == OT_DEVICE_ROLE_DISABLED || role == OT_DEVICE_ROLE_DETACHED)
            {
                GPIO_write(CONFIG_GPIO_GLED, CONFIG_GPIO_LED_OFF);
                GPIO_write(CONFIG_GPIO_RLED, CONFIG_GPIO_LED_ON);

                if (role == OT_DEVICE_ROLE_DETACHED)
                {
                    OAD_pause();
                }
            }
            else
            {
                GPIO_write(CONFIG_GPIO_GLED, CONFIG_GPIO_LED_ON);
                GPIO_write(CONFIG_GPIO_RLED, CONFIG_GPIO_LED_OFF);
            }
            break;
        }

        case OADRegister:
        {
            OAD_processCtrlEvents(event);
            break;
        }

        case OADQueue:
        {
            OAD_processQueue();
            break;
        }

        default:
            break;
    }
}
