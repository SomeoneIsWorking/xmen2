/* See native_thunks.h. */
#include "native_thunks.h"

#include "host_imports.h"
#include "kept_state.h"
#include "x2_log.h"

#include <deque>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <strings.h>

/* ---- native import thunks ---------------------------------------------
 *
 * Some imports are implemented natively but are not another guest module,
 * so binding cannot point their IAT slot at a guest body. Their IAT entries
 * receive synthetic guest addresses owned by the host-import dispatcher.
 *
 * So each such slot gets a synthetic address in a range this dispatcher owns,
 * and a call to one runs the stub. The range is deliberately NOT mapped: it is
 * never executed as code and never dereferenced, so leaving it unmapped means
 * a stray READ of one faults instead of returning a plausible word.
 *
 * The test for "implemented natively" is the one thing here that must not be
 * assumed: it compares the stub's address against the aborting default. A
 * module whose import is still the weak stub gets no thunk, and stays
 * poisoned, so nothing is silently promoted to "working".
 */
namespace x2::native {
NativeThunk g_native_thunk[THUNK_MAX];
int g_native_thunk_count;
} // namespace x2::native

using x2::native::g_native_thunk;
using x2::native::g_native_thunk_count;

/* The address a suspended game knows this callback by, while it waits for it.
 */
static uint32_t kept_callback(void (*fn)(CPU *), const char *owner,
                              const char *name, void *ctx) {
  for (int i = 0; i < g_native_thunk_count; i++) {
    x2::native::NativeThunk &thunk = g_native_thunk[i];
    if (!thunk.stub && strcmp(thunk.mod, owner) == 0 &&
        strcmp(thunk.sym, name) == 0) {
      thunk = {fn, owner, name, ctx};
      return THUNK_BASE + (uint32_t)i * 16u;
    }
  }
  return 0;
}

/*
 * A guest-callable address for an import this host implements.
 *
 * The answer comes from the host import registry (host_imports.h), which is a
 * property of this binary: an entry in the registry is an implementation.
 *
 * `sym` NULL means look up `ordinal` instead; WS2_32 is imported that way.
 *
 * The same import asked for twice gets the same address: GetProcAddress can be
 * called in a loop, and minting a fresh thunk per call both exhausts the table
 * and makes two pointers to one function compare unequal.
 */
uint32_t x86_native_thunk_at(const char *mod, const char *sym,
                             uint32_t ordinal) {
  const char *dll = NULL;
  const HostImport *e = host_import_find(mod, sym, ordinal, &dll);
  int i;
  if (!e)
    return 0;
  for (i = 0; i < g_native_thunk_count; i++)
    if (g_native_thunk[i].stub == e->stub && g_native_thunk[i].mod == dll)
      return THUNK_BASE + (uint32_t)i * 16u;
  if (g_native_thunk_count == THUNK_MAX)
    return 0;
  /* The registry's strings, not the caller's: `mod` and `sym` can point into
     a mapped image's import directory, and a report reads them much later. */
  g_native_thunk[g_native_thunk_count].stub = e->stub;
  g_native_thunk[g_native_thunk_count].mod = dll;
  g_native_thunk[g_native_thunk_count].sym = e->sym;
  g_native_thunk_count++;
  return THUNK_BASE + (uint32_t)(g_native_thunk_count - 1) * 16u;
}

uint32_t x86_native_thunk(const char *mod, const char *sym) {
  return sym ? x86_native_thunk_at(mod, sym, 0) : 0;
}

/*
 * A synthetic guest address for a native C function that is NOT an import.
 *
 * The thunk range above exists so guest code can call native implementations of
 * things it imports. Substituting an engine class through ARK needs the same
 * trick for a different reason: libIGCore is handed function POINTERS at
 * registration (getClassMetaSafe, retrieveVTablePointer, arkRegisterInitialize)
 * and calls them back later, and every slot of the class's vtable is a pointer
 * the engine will dispatch through. Those must be addresses the guest can call,
 * and a host function pointer is 64 bits and in the wrong address space.
 *
 * Same table, same dispatch, same ring entries -- the only difference is that
 * the slot is claimed directly rather than found by import name. `owner` and
 * `name` are what a boundary-ring line or a fault report will say, so they are
 * required: an anonymous callback is one that cannot be identified in the very
 * report that needs to name it.
 */
uint32_t x86_native_callback(void (*fn)(CPU *), const char *owner,
                             const char *name, void *ctx) {
  if (!fn || !owner || !name) {
    x2_log_error("x86_native_callback: refusing to register an "
                 "unnamed or NULL callback (fn=%p owner=%s name=%s)\n",
                 (void *)fn, owner ? owner : "(null)", name ? name : "(null)");
    abort();
  }
  if (const uint32_t kept = kept_callback(fn, owner, name, ctx))
    return kept;
  if (g_native_thunk_count == THUNK_MAX) {
    x2_log_error("x86_native_callback: the %d-entry synthetic address "
                 "table is full; %s::%s cannot be given a guest "
                 "address. Raise THUNK_MAX.\n",
                 THUNK_MAX, owner, name);
    abort();
  }
  g_native_thunk[g_native_thunk_count].stub = fn;
  g_native_thunk[g_native_thunk_count].mod = owner;
  g_native_thunk[g_native_thunk_count].sym = name;
  g_native_thunk[g_native_thunk_count].ctx = ctx;
  g_native_thunk_count++;
  return THUNK_BASE + (uint32_t)(g_native_thunk_count - 1) * 16u;
}

/*
 * Entry points of a module this host implements but NOTHING statically imports.
 *
 * x86_native_thunk above answers by searching the mapped modules' IMPORT
 * tables, which is right for a symbol some module links against -- and useless
 * for one the guest resolves at run time. XMen2.exe builds the path to
 * dinput8.dll from GetSystemDirectoryA, LoadLibraryAs it and asks for
 * DirectInput8Create by name; no import table mentions either, so there was
 * nothing for GetProcAddress to find and input was disabled wholesale
 * (issue #32).
 *
 * Registering here is also what makes "does this host implement that module"
 * answerable from ONE place: LoadLibraryA used to consult a hand-written list
 * of module names, which is a second source of truth that drifts from the set
 * of functions actually implemented.
 */
#define NATIVE_EXPORT_MAX 32
static struct {
  const char *mod, *sym;
  uint32_t addr;
} g_nexport[NATIVE_EXPORT_MAX];
static int g_nnexport;

void x86_native_export(const char *mod, const char *sym, void (*fn)(CPU *)) {
  if (g_nnexport == NATIVE_EXPORT_MAX) {
    x2_log_error("x86_native_export: the %d-entry table is full; "
                 "%s!%s cannot be published.\n",
                 NATIVE_EXPORT_MAX, mod, sym);
    abort();
  }
  g_nexport[g_nnexport].mod = mod;
  g_nexport[g_nnexport].sym = sym;
  g_nexport[g_nnexport].addr = x86_native_callback(fn, mod, sym, NULL);
  g_nnexport++;
}

uint32_t x86_native_export_addr(const char *mod, const char *sym) {
  int i;
  if (!mod || !sym)
    return 0;
  for (i = 0; i < g_nnexport; i++)
    if (strcasecmp(g_nexport[i].mod, mod) == 0 &&
        strcmp(g_nexport[i].sym, sym) == 0)
      return g_nexport[i].addr;
  return 0;
}

int x86_native_module_implemented(const char *mod) {
  int i;
  if (!mod)
    return 0;
  for (i = 0; i < g_nnexport; i++)
    if (strcasecmp(g_nexport[i].mod, mod) == 0)
      return 1;
  return 0;
}

void x86_native_export_report(void) {
  int i;
  if (!g_nnexport) {
    x2_log_info("  native exports: none registered -- no module is offered to "
                "LoadLibraryA beyond the ones this host maps.\n");
    return;
  }
  x2_log_info(
      "  native exports (resolvable by LoadLibraryA + GetProcAddress):\n");
  for (i = 0; i < g_nnexport; i++)
    x2_log_info("        %-14s %-24s 0x%08x\n", g_nexport[i].mod,
                g_nexport[i].sym, g_nexport[i].addr);
}

/* Which import a thunk address belongs to, for diagnostics. A thunk that is
   DEREFERENCED rather than called means the import is data, not a function --
   and a thunk cannot serve data, so that import needs a real value. */
const char *x86_thunk_name(uint32_t addr, const char **mod) {
  uint32_t i;
  if (addr < THUNK_BASE || addr >= THUNK_BASE + (uint32_t)THUNK_MAX * 16u)
    return NULL;
  i = (addr - THUNK_BASE) / 16u;
  if ((int)i >= g_native_thunk_count)
    return NULL;
  *mod = g_native_thunk[i].mod;
  return g_native_thunk[i].sym;
}

unsigned int x86_thunk_count(void) {
  return (unsigned int)g_native_thunk_count;
}
unsigned int x86_thunk_capacity(void) { return (unsigned int)THUNK_MAX; }

namespace x2::native {

static bool is_import(const NativeThunk &thunk) {
  const HostImport *import = host_import_find(thunk.mod, thunk.sym, 0, NULL);
  return !thunk.ctx && import && import->stub == thunk.stub;
}

void native_thunks_state(x2::kept::Stream &stream) {
  /* The names of callbacks waiting for their owners. */
  static std::deque<std::string> names;
  auto count = static_cast<uint32_t>(g_native_thunk_count);
  stream.count(count);
  if (count > THUNK_MAX || count < static_cast<uint32_t>(g_native_thunk_count))
    throw x2::kept::Error("Another version of the game was suspended.");
  for (uint32_t i = 0; i < count; i++) {
    NativeThunk &thunk = g_native_thunk[i];
    const bool here = static_cast<int>(i) < g_native_thunk_count;
    std::string mod = here ? thunk.mod : "", sym = here ? thunk.sym : "";
    uint8_t import = here && is_import(thunk);
    stream.text(mod);
    stream.text(sym);
    stream.value(import);
    if (!stream.loading())
      continue;
    if (here) {
      if (mod != thunk.mod || sym != thunk.sym)
        throw x2::kept::Error("Another version of the game was suspended.");
      continue;
    }
    if (import) {
      const char *dll = NULL;
      const HostImport *found =
          host_import_find(mod.c_str(), sym.c_str(), 0, &dll);
      if (!found)
        throw x2::kept::Error("Another version of the game was suspended.");
      thunk = {found->stub, dll, found->sym, NULL};
      continue;
    }
    thunk = {NULL, names.emplace_back(mod).c_str(),
             names.emplace_back(sym).c_str(), NULL};
  }
  g_native_thunk_count = static_cast<int>(count);
}

bool native_thunks_all_found() {
  for (int i = 0; i < g_native_thunk_count; i++)
    if (!g_native_thunk[i].stub) {
      x2_log_error("suspended game: nothing here is %s of %s any more\n",
                   g_native_thunk[i].sym, g_native_thunk[i].mod);
      return false;
    }
  return true;
}

} // namespace x2::native
