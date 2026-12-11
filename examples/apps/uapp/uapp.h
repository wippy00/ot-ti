#ifndef UAPP_H
#define UAPP_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    NetworkSetup,
    NetworkJoined,
    NetworkJoinFailed,
    DeviceRoleChanged,
    OADRegister,
    OADQueue,
} appEvent_e;

void appQueueInit(void);

bool app_waitEvent(appEvent_e *event);

void app_postEvt(appEvent_e event);

void processOtStackEvents(uint8_t event, void *aContext);

void processEvent(appEvent_e event);

#endif
