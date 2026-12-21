/* Simbolos que el nucleo espera que defina el frontend */
#include "burnint.h"
#include <unzip.h>

TCHAR szAppEEPROMPath[MAX_PATH] = "mass:/FBA/nvram/";
TCHAR szAppHiscorePath[MAX_PATH] = "mass:/FBA/hiscore/";
TCHAR szAppSamplesPath[MAX_PATH] = "mass:/FBA/samples/";
TCHAR szAppBlendPath[MAX_PATH] = "mass:/FBA/blend/";

bool bDoIpsPatch = false;
void IpsApplyPatches(UINT8*, char*) {}
void Reinitialise() {}

char* TCHARToANSI(const TCHAR* pszInString, char* pszOutString, INT32 nOutSize)
{
    static char buf[1024];
    if (pszOutString) {
        strncpy(pszOutString, pszInString, nOutSize);
        if (nOutSize > 0) pszOutString[nOutSize - 1] = 0;
        return pszOutString;
    }
    strncpy(buf, pszInString, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    return buf;
}

/* Carga un archivo de un zip (lo usan las muestras de sonido) */
INT32 __cdecl ZipLoadOneFile(char* arcName, const char* fileName, void** Dest, INT32* pnWrote)
{
    char path[MAX_PATH];
    size_t l = strlen(arcName);
    if (l > 4 && !strcasecmp(arcName + l - 4, ".zip")) snprintf(path, sizeof(path), "%s", arcName);
    else snprintf(path, sizeof(path), "%s.zip", arcName);

    unzFile z = unzOpen(path);
    if (!z) return 1;
    int r = unzGoToFirstFile(z);
    unz_file_info info;
    char name[256];
    int found = 0;
    while (r == UNZ_OK) {
        unzGetCurrentFileInfo(z, &info, name, sizeof(name), NULL, 0, NULL, 0);
        if (!fileName || !strcasecmp(name, fileName)) { found = 1; break; }
        r = unzGoToNextFile(z);
    }
    if (!found || unzOpenCurrentFile(z) != UNZ_OK) { unzClose(z); return 1; }
    if (*Dest == NULL) *Dest = malloc(info.uncompressed_size);
    if (!*Dest) { unzCloseCurrentFile(z); unzClose(z); return 1; }
    int got = unzReadCurrentFile(z, *Dest, info.uncompressed_size);
    unzCloseCurrentFile(z);
    unzClose(z);
    if (pnWrote) *pnWrote = got > 0 ? got : 0;
    return got == (int)info.uncompressed_size ? 0 : 1;
}

/* kabuki.cpp (usado por Mitchell/Pang) referencia variables de CPS1;
   mientras el driver de CPS no este compilado, se definen aqui. */

/* trazas de depuracion del nucleo (ver ps2trace.h) */
void (*BurnTrace)(const char *msg) = NULL;
