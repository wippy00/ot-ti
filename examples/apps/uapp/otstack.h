#ifndef OTSTACK_H
#define OTSTACK_H

#include <stdbool.h>
#include <stdint.h>

#include <openthread/instance.h>

typedef void (*OtStack_EventsCallback_t)(uint8_t event, void *aContext);

#define OT_STACK_EVENT_NWK_NOT_JOINED       0x01
#define OT_STACK_EVENT_NWK_JOIN_IN_PROGRESS 0x02
#define OT_STACK_EVENT_NWK_JOINED           0x03
#define OT_STACK_EVENT_NWK_JOINED_FAILURE   0x04
#define OT_STACK_EVENT_NWK_DATA_CHANGED     0x05
#define OT_STACK_EVENT_DEV_ROLE_CHANGED     0x06

void OtStack_taskCreate(void);

void OtStack_registerCallback(OtStack_EventsCallback_t appCB);

bool OtStack_setupInterfaceAndNetwork(void);

bool OtStack_setupNetwork(void);

otInstance *OtInstance_get(void);

#endif
