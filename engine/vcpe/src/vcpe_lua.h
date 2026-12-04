/* Optional Lua 5.1 embedding. No PSP dependency: use the same VM in host tests.
 * Link Lua separately; the application supplies the licensed interpreter. */
#ifndef VCPE_LUA_H
#define VCPE_LUA_H
#include <stddef.h>
#include "vcpe_math.h"
typedef struct lua_State lua_State;
typedef struct {
    lua_State *state;
    size_t used, peak, limit;
    unsigned instructions, instruction_limit;
    unsigned frame_budget, sandboxed;
    double fixed_time_value,fixed_clock_value;
    unsigned save_cap,save_version;
    VcpeRng lua_rng;
    char error[1024];
} VcpeLua;

/* The standard libraries need a minimum cap of 64 KiB. */
int vcpe_lua_open(VcpeLua *vm, size_t memory_limit);
/* Open base/table/string/math only; disables loadfile/dofile and leaves io/os/package/debug absent. */
int vcpe_lua_open_sandboxed(VcpeLua *vm,size_t memory_limit);
/* In frame-budget mode, reset once at frame start. All script calls in that frame share the same instruction cap. */
void vcpe_lua_frame_begin(VcpeLua *vm);
void vcpe_lua_rng_seed(VcpeLua *vm,unsigned seed);
/* Adds vcpe_save.read(name) and vcpe_save.write(name, bytes), capped at max_bytes. */
int vcpe_lua_bind_save(VcpeLua *vm,unsigned max_bytes,unsigned version);
void vcpe_lua_close(VcpeLua *vm);
/* Set zero to disable the per-call instruction bound during content loading. */
void vcpe_lua_instruction_limit(VcpeLua *vm, unsigned limit);
int vcpe_lua_file(VcpeLua *vm, const char *path);
int vcpe_lua_string(VcpeLua *vm, const char *source, const char *name);
/* Function and arguments must be on the Lua stack. Errors restore the stack. */
int vcpe_lua_call(VcpeLua *vm, int nargs, int nresults);
const char *vcpe_lua_error(const VcpeLua *vm);
/* os.time() returns t and os.clock() counts in fixed 1/60 s steps from 0; sandbox mode exposes only those two calls.
 * Scripts that seed from the clock run the same each time. Call after opening the VM. */
void vcpe_lua_fixed_clock(VcpeLua *vm, double t);
#endif
