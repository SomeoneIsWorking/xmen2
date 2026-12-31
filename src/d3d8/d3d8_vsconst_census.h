#pragma once

#include <cstdint>

struct X86pCpu;

/* Which guest functions fill the vertex-shader constants -- the bone palette
   (issue #80). A census of distinct call sites, printed with its denominator:
   "no call site identified" and "this never ran" are different findings. */
void d3d8_vsconst_note(X86pCpu *C, uint32_t ret, uint32_t first,
                       uint32_t count);
int d3d8_vsconst_caller_line(char *buf, int n);
void d3d8_vsconst_caller_report(void);
