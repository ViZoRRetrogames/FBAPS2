/* Trazas de depuracion para PS2: el frontend activa BurnTrace solo en los primeros frames */
#ifndef PS2TRACE_H
#define PS2TRACE_H
extern void (*BurnTrace)(const char *msg);
#define PS2TRACE(m) do { if (BurnTrace) BurnTrace(m); } while (0)
#endif
