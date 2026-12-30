/* ---------- dfalloc.c ---------- */

#include "dflat.h"

/* This path must work even when there is no room for a dialog. */
void MemoryWarning(void)
{
    static const char msg[] = " Low memory. Save and close a document. Press a key. ";
    static unsigned saved[sizeof(msg)];
    RECT rc = {12, 29, 12 + sizeof(msg) - 2, 29};
    unsigned i;
    getvideo(rc, saved);
    for (i = 0; msg[i]; i++)
        PutVideoChar(rc.lf + i, rc.tp, 0x7000 | msg[i]);
    getkey();
    storevideo(rc, saved);
}

/* Legacy UI allocations use the reserved workspace. Never jump into an
   initialization function that has already returned. */
extern jmp_buf AllocError;
static void AllocationError(void)
{
    MemoryWarning();
    longjmp(AllocError, 1);
}

void *DFcalloc(size_t nitems, size_t size)
{
	void *rtn = calloc(nitems, size);
	if (size && rtn == NULL)
		AllocationError();
	return rtn;
}

void *DFmalloc(size_t size)
{
	void *rtn = malloc(size);
	if (size && rtn == NULL)
		AllocationError();
	return rtn;
}

void *DFrealloc(void *block, size_t size)
{
	void *rtn = (block == NULL)
	  ? malloc(size) /* *** new in 0.6e *** */
	  : realloc(block, size);
	if (size && rtn == NULL)
		AllocationError();
	return rtn;
}
