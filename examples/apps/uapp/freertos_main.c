#include <stdint.h>

#include <FreeRTOS.h>
#include <task.h>

#include <ti/drivers/Board.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/NVS.h>
#include <ti/drivers/AESECB.h>
#include <ti/drivers/SHA2.h>
#include <ti/drivers/ECDSA.h>
#include <ti/drivers/ECDH.h>
#include <ti/drivers/ECJPAKE.h>

#include "task_config.h"

extern int app_main(int argc, char *argv[]);

static StackType_t  sAppTaskStack[TASK_CONFIG_APP_TASK_STACK_WORDS];
static StaticTask_t sAppTaskBuffer;

static void appTask(void *pvParameters)
{
    (void)pvParameters;
    (void)app_main(0, NULL);
}

int main(void)
{
    Board_init();
    GPIO_init();
    NVS_init();
    AESECB_init();
    SHA2_init();
    ECDSA_init();
    ECDH_init();
    ECJPAKE_init();

    if (xTaskCreateStatic(appTask,
                          "APP",
                          TASK_CONFIG_APP_TASK_STACK_WORDS,
                          NULL,
                          TASK_CONFIG_APP_TASK_PRIORITY,
                          sAppTaskStack,
                          &sAppTaskBuffer) == NULL)
    {
        while (1)
        {
        }
    }

    vTaskStartScheduler();

    while (1)
    {
    }
}
