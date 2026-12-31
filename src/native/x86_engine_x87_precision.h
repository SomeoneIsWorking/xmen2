/*
 * WHICH PRECISION THE GUEST'S x87 ARITHMETIC IS COMPUTED IN.
 *
 * Where the host has no x87 unit -- the browser, ARM64 Linux, Android and
 * Apple Silicon -- extended precision is software, and it was a fifth of the
 * browser's guest worker (#162). `x87.double` (on by default) computes in
 * binary64 there, with nothing a player can see broken; the registers keep the
 * guest's 80 bits, and what binary64 cannot answer goes the exact way.
 * An x87 host keeps its exact unit: the mode is refused there.
 */
#pragma once

struct X86pCpu;

namespace x2::native {

/* Selects `cpu`'s arithmetic from `x87.double`. Called for every CPU that
   runs guest code, beside the census attach. */
void x86_engine_x87_precision_attach(struct X86pCpu *cpu);

} // namespace x2::native
