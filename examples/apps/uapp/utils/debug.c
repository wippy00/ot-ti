#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

#include <ti/drivers/UART2.h>
#include "ti_drivers_config.h"

#include "debug.h"

#define LOG_BUFFER_SIZE 256

static UART2_Handle      sUart     = NULL;
static SemaphoreHandle_t sLogMutex = NULL;

void initUARTDebug(void)
{
    UART2_Params params;

    UART2_Params_init(&params);
    params.baudRate = 115200;
    params.readMode = UART2_Mode_BLOCKING;
    params.writeMode = UART2_Mode_BLOCKING;

    sUart = UART2_open(CONFIG_UART2_0, &params);
    if (sUart == NULL)
    {
        while (1)
        {
        }
    }

    sLogMutex = xSemaphoreCreateMutex();
    if (sLogMutex == NULL)
    {
        while (1)
        {
        }
    }
}

void logMessage(const char *fmt, ...)
{
    char    buffer[LOG_BUFFER_SIZE];
    va_list args;
    int     len;
    size_t  toWrite;
    size_t  written;

    if (sUart == NULL)
    {
        return;
    }

    if (xSemaphoreTake(sLogMutex, portMAX_DELAY) != pdTRUE)
    {
        return;
    }

    va_start(args, fmt);
    len = vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    if (len > 0)
    {
        toWrite = (len < (int)sizeof(buffer)) ? (size_t)len : (sizeof(buffer) - 1);
        (void)UART2_write(sUart, buffer, toWrite, &written);
        (void)UART2_write(sUart, "\r\n", 2, &written);
    }

    xSemaphoreGive(sLogMutex);
}

void otPlatUartReceived(const uint8_t *aBuf, uint16_t aBufLength);
void otPlatUartSendDone(void);

void otPlatUartReceived(const uint8_t *aBuf, uint16_t aBufLength)
{
    (void)aBuf;
    (void)aBufLength;
}

void otPlatUartSendDone(void)
{
}
