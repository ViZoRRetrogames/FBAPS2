#include <malloc.h>
// FB Alpha memory management module

// The purpose of this module is to offer replacement functions for standard C/C++ ones 
// that allocate and free memory.  This should help deal with the problem of memory
// leaks and non-null pointers on game exit.

#include "burnint.h"

//#define LOG_MEMORY_USAGE

#define MAX_MEM_PTR	0x400 // more than 1024 malloc calls should be insane...

static UINT8 *memptr[MAX_MEM_PTR]; // pointer to allocated memory
static INT32 memsize[MAX_MEM_PTR];
static INT32 mem_allocated;

// this should be called early on... BurnDrvInit?

void BurnInitMemoryManager()
{
	memset (memptr, 0, MAX_MEM_PTR * sizeof(UINT8 **));
	memset (memsize, 0, MAX_MEM_PTR * sizeof(INT32));
	mem_allocated = 0;
}

// should we pass the pointer as a variable here so that we can save a pointer to it
// and then ensure it is NULL'd in BurnFree or BurnExitMemoryManager?

#if defined(BUILD_PS2)
/* PS2: zona de memoria reservada para el nucleo.
   El frontend reserva al arrancar un unico bloque grande y toda la memoria de
   los juegos sale de ahi. Al salir del juego la zona queda vacia entera, asi
   que nada de lo que reserve el sistema mientras se juega (ficheros, texturas,
   librerias) puede partirla: el siguiente juego vuelve a tener todo el bloque. */
static UINT8 *arena_base = NULL;
static UINT32 arena_size = 0;
static UINT32 arena_off[MAX_MEM_PTR];	// bloques ocupados, ordenados por direccion
static UINT32 arena_len[MAX_MEM_PTR];
static INT32 arena_n = 0;
UINT32 nBurnPS2ArenaPeak = 0;

void BurnPS2ArenaSetup(void *base, UINT32 size)
{
	UINT32 a = ((UINT32)base + 127) & ~127;
	arena_base = (UINT8*)a;
	arena_size = size - (a - (UINT32)base);
	arena_n = 0;
}

static UINT8 *arena_alloc(UINT32 size)
{
	if (!arena_base || arena_n >= MAX_MEM_PTR) return NULL;
	size = (size + 127) & ~127;
	UINT32 pos = 0;
	INT32 k;
	for (k = 0; k < arena_n; k++) {			// primer hueco donde quepa
		if (arena_off[k] - pos >= size) break;
		pos = arena_off[k] + arena_len[k];
	}
	if (k == arena_n && arena_size - pos < size) return NULL;
	for (INT32 j = arena_n; j > k; j--) { arena_off[j] = arena_off[j - 1]; arena_len[j] = arena_len[j - 1]; }
	arena_off[k] = pos; arena_len[k] = size; arena_n++;
	if (pos + size > nBurnPS2ArenaPeak) nBurnPS2ArenaPeak = pos + size;
	return arena_base + pos;
}

static INT32 arena_free(UINT8 *p)
{
	if (!arena_base || p < arena_base || p >= arena_base + arena_size) return 0;
	UINT32 off = p - arena_base;
	for (INT32 k = 0; k < arena_n; k++) {
		if (arena_off[k] == off) {
			for (INT32 j = k; j < arena_n - 1; j++) { arena_off[j] = arena_off[j + 1]; arena_len[j] = arena_len[j + 1]; }
			arena_n--;
			return 1;
		}
	}
	return 1;
}

static void sys_or_arena_free(UINT8 *p)
{
	if (!arena_free(p)) free(p);
}
#else
#define sys_or_arena_free(p) free(p)
#endif

// call instead of 'malloc'
UINT8 *BurnMalloc(INT32 size)
{
	for (INT32 i = 0; i < MAX_MEM_PTR; i++)
	{
		if (memptr[i] == NULL) {
#if defined(BUILD_PS2)
			memptr[i] = arena_alloc(size);
			if (memptr[i] == NULL) memptr[i] = (UINT8*)memalign(128, size);	// PS2: alineado para poder enviarlo por DMA al GS
#else
			memptr[i] = (UINT8*)malloc(size);
#endif

			if (memptr[i] == NULL) {
				bprintf (0, _T("BurnMalloc failed to allocate %d bytes of memory!\n"), size);
				return NULL;
			}

			memset (memptr[i], 0, size); // set contents to 0

			mem_allocated += size;
			memsize[i] = size;

#ifdef LOG_MEMORY_USAGE
			bprintf (0, _T("BurnMalloc allocated %d bytes of memory (%d bytes total allocated)!\n"), size, mem_allocated);
#endif

			return memptr[i];
		}
	}

	bprintf (0, _T("BurnMalloc called too many times!\n"));

	return NULL; // Freak out!
}

// call instead of "free"
void _BurnFree(void *ptr)
{
	UINT8 *mptr = (UINT8*)ptr;

	for (INT32 i = 0; i < MAX_MEM_PTR; i++)
	{
		if (memptr[i] == mptr) {
			sys_or_arena_free (memptr[i]);
			memptr[i] = NULL;

			mem_allocated -= memsize[i];
			memsize[i] = 0;

			break;
		}
	}
}

// call in BurnDrvExit?

void BurnExitMemoryManager()
{
	for (INT32 i = 0; i < MAX_MEM_PTR; i++)
	{
		if (memptr[i] != NULL) {
#if defined FBA_DEBUG
			bprintf(PRINT_ERROR, _T("BurnExitMemoryManager had to free mem pointer %i (%d bytes)\n"), i, memsize[i]);
#endif
			sys_or_arena_free (memptr[i]);
			memptr[i] = NULL;

			mem_allocated -= memsize[i];
			memsize[i] = 0;
		}
	}

	mem_allocated = 0;
#if defined(BUILD_PS2)
	arena_n = 0;
#endif
}
