// NetLog.h — printf-style log that goes to UART0 and to one telnet client on port 23.
// The USB port is the HID device the PC sees, so there is no USB serial. A backlog is kept so a
// client that connects late still sees the boot.

#pragma once

#include <WiFi.h>
#include <stdarg.h>

#define NETLOG_BACKLOG 4096

static char logBuf[NETLOG_BACKLOG];
static size_t logHead = 0;  // total bytes ever logged; logBuf is a ring indexed by logHead % size
static size_t logSent = 0;  // how far the telnet client has been fed
static SemaphoreHandle_t logMux = NULL;
static WiFiServer logServer(23);
static WiFiClient logClient;

// Safe from any task
static void logf(const char* fmt, ...) {
  char line[192];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(line, sizeof(line), fmt, args);
  va_end(args);
  if (n <= 0) return;
  if (n >= (int)sizeof(line)) n = sizeof(line) - 1;
  Serial.write((const uint8_t*)line, n);
  if (!logMux) return;
  xSemaphoreTake(logMux, portMAX_DELAY);
  for (int i = 0; i < n; i++) logBuf[logHead++ % NETLOG_BACKLOG] = line[i];
  xSemaphoreGive(logMux);
}

static void logBegin() {
  logMux = xSemaphoreCreateMutex();
}

// Call once Wi-Fi is up
static void logListen() {
  logServer.begin();
}

// Call from loop(): accepts a client and feeds it whatever it has not seen yet
static void logLoop() {
  if (logServer.hasClient()) {
    logClient.stop();  // newest client wins
    logClient = logServer.accept();
    logSent = 0;
  }
  if (!logClient.connected()) return;
  char chunk[256];
  size_t n = 0;
  xSemaphoreTake(logMux, portMAX_DELAY);
  if (logHead - logSent > NETLOG_BACKLOG) logSent = logHead - NETLOG_BACKLOG;
  while (logSent < logHead && n < sizeof(chunk)) chunk[n++] = logBuf[logSent++ % NETLOG_BACKLOG];
  xSemaphoreGive(logMux);
  if (n) logClient.write((const uint8_t*)chunk, n);
}
