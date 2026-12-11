#ifndef DEBUG_H
#define DEBUG_H

#include <stdarg.h>

void initUARTDebug(void);

void logMessage(const char *fmt, ...);

#endif
