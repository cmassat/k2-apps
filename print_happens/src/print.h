// Prints designs on a network printer, as pages of PWG raster over IPP.
#ifndef PRINT_H
#define PRINT_H

#include "design.h"

typedef enum PrintResult
{
	PRINT_DONE, PRINT_FAILED, PRINT_STOPPED
} PrintResult;

PrintResult print_design(const Design * d, const char * printer);  // shows how far it is, on a dialog
char print_error(void);                 // K2IppError, after PRINT_FAILED
unsigned print_status(void);

#endif
