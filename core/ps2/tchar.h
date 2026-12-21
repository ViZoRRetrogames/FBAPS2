/* TCHAR y compatibilidad para PS2 (todo en char) */
#ifndef PS2_TCHAR_H
#define PS2_TCHAR_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <wchar.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef MAX_PATH
#define MAX_PATH 512
#endif
#undef __fastcall
#define __fastcall
#define _T(x) x
#define _tfopen fopen
#define _stprintf sprintf
#define _tcslen strlen
#define _tcscpy strcpy
#define _tcstol strtol
#define _istspace isspace
#define _tcsncmp strncmp
#define _tcsncpy strncpy
#define _tcsicmp strcasecmp
#define _stricmp strcasecmp
#define stricmp strcasecmp
#define _strnicmp strncasecmp
#define strnicmp strncasecmp
#define _ftprintf fprintf
#define _tcscmp strcmp
#define _tcsstr strstr
#define _tcschr strchr
#define _tcsrchr strrchr
#define _stscanf sscanf
#define _tcstok strtok
typedef char TCHAR;
extern int kNetGame;
extern int bRunPause;
#endif
