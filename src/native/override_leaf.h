/*
 * override_leaf.h -- native overrides a direct guest CALL completes in place.
 *
 * A guest CALL to a native override otherwise ends the JIT block, hands the
 * address back to the dispatcher, runs the override there and resumes at the
 * return address: two block exits and a dispatcher pass for what is often a
 * few loads and stores. x86port can instead call a leaf from inside the
 * translated CALL (x86p_jit_engine_set_leaves). A leaf entered with the return
 * address pushed either completes the whole call -- its result, its RET and
 * whatever arguments the callee pops -- and returns 1, or changes nothing and
 * returns 0, and the CALL then reaches the override the ordinary way.
 *
 * A leaf runs inside a translated block, so it must never run guest code, wait,
 * or give up the guest lock: any of those can retire the block the leaf returns
 * into. An override that can need its guest body has the body's cases decline.
 *
 * Each leaf is the native half of its own override, which runs the leaf first
 * and its guest body when the leaf declines, so the two paths share one
 * implementation of every answer.
 */
#ifndef X2_OVERRIDE_LEAF_H
#define X2_OVERRIDE_LEAF_H

#include "jit_engine.h"
#include "x86rt.h"

#include <stdint.h>

typedef int (*x86_override_leaf_fn)(CPU *C);

/* Declare `leaf` as the override at module!linked_ep's in-place form. The
   override itself is registered with x86_register_override as before. */
void x86_register_override_leaf(const char *module, uint32_t linked_ep,
                                x86_override_leaf_fn leaf);

/* Declare `leaf` for the guest function at module!linked_ep, which has no
   override: a declined call runs the guest's own code, chained like any CALL,
   so this is for a function whose answer is often known without running it. */
void x86_register_guest_leaf(const char *module, uint32_t linked_ep,
                             x86_override_leaf_fn leaf);

/* Declare the bound thunk at `thunk` leaf-safe: its whole dispatch, stub
   included, completes the call without running guest code or releasing the
   guest lock. Its owner promises that; x86_override_leaf_forbid enforces it.
   The leaf-safe import fast-path handlers need no registration. */
void x86_register_thunk_leaf(uint32_t thunk);

/* The contract guard: aborts, naming the leaf and `what` it attempted, when
   this thread is running a leaf. Called where guest execution begins and
   where the guest lock is released. */
void x86_override_leaf_forbid(const char *what);

/* x86port's leaf resolver: the leaf for a CALL to mapped `target`, a direct
   one while translating or one through a register or memory at run time. */
X86pJitLeafFn x86_override_leaf_at(uint32_t target, void *user);

/* Install the resolver on `jit` unless `jit.leaves=0` or the stack check is
   configured, whose record every override call must reach. */
int x86_override_leaves_install(X86pJitEngine *jit, char *reason,
                                unsigned reason_len);

/* One line: per leaf, calls completed in place and calls declined. */
void x86_override_leaves_report(void);

/* One heartbeat line: the leaves that completed calls since the previous
   line, busiest first -- the per-call denominator for a leaf's profile
   share. */
void x86_override_leaves_heartbeat(void);

#endif
