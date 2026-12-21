/* Interpreter-only dispatch stub for Sonic1Genesis.
 *
 * The segagenesisrecomp LLE build executes the imported ROM with its
 * clean-room 68000 interpreter (GENESIS_LLE_BUILD=1, native share 0%),
 * so CI needs no ROM and no ROM-derived generated C: this empty
 * dispatch table replaces the recompiler's <prefix>_dispatch.c and
 * every call_by_address() falls through to the interpreter fallback
 * (dispatch_override / genesis_log_dispatch_miss path in the runner).
 * Verified on Linux: Green Hill gameplay with this stub linked in
 * place of the generated dispatch + parts. */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef SONIC_ENGINE_HEADERS
#include "genesis_runtime.h"
#include "game_spec.h"
#else
typedef void (*RecompFuncPtr)(void);
extern uint32_t recomp_resolve_ram_trampoline(uint32_t addr);
extern int recomp_dispatch_ram_stub(uint32_t addr);
extern void genesis_log_dispatch_miss(uint32_t addr);
extern uint64_t g_frame_count;
extern int *g_rte_pending_ptr;
#define g_rte_pending (*g_rte_pending_ptr)
#endif

int game_dispatch_table_size(void) { return 0; }
uint32_t game_dispatch_table_addr(int i) { (void)i; return 0; }
int game_instruction_hook_site(uint32_t pc) { (void)pc; return 0; }

typedef struct RecompTailFrame {
  int pending;
  uint32_t addr;
  struct RecompTailFrame *prev;
} RecompTailFrame;
static RecompTailFrame *g_recomp_tail_frame = NULL;

void *recomp_tail_frame_get(void) { return g_recomp_tail_frame; }
void recomp_tail_frame_set(void *frame) {
  g_recomp_tail_frame = (RecompTailFrame *)frame;
}
void recomp_tail_frame_walk(void (*visit)(int, uint32_t, void *), void *user) {
  for (RecompTailFrame *f = g_recomp_tail_frame; f; f = f->prev)
    visit(f->pending, f->addr, user);
}
void recomp_tail_call(uint32_t addr) {
  if (!g_recomp_tail_frame) {
    fprintf(stderr, "recompiled tail call without dispatch frame at $%06X\n",
            addr & 0xFFFFFFu);
    exit(2);
  }
  g_recomp_tail_frame->addr = addr & 0xFFFFFFu;
  g_recomp_tail_frame->pending = 1;
}
static void recomp_dispatch_once(uint32_t addr) {
  addr = recomp_resolve_ram_trampoline(addr);
  if (recomp_dispatch_ram_stub(addr)) return;
  /* Empty table: no native function. The runner's interpreter
   * fallback owns execution in the LLE build. */
#ifdef SONIC_ENGINE_HEADERS
  if (!g_game_spec.dispatch_override || !g_game_spec.dispatch_override(addr))
#endif
    genesis_log_dispatch_miss(addr);
}
static void recomp_drain_tailcalls(RecompTailFrame *frame) {
  unsigned guard = 0;
  uint64_t guard_frame = g_frame_count;
  while (frame->pending) {
    uint32_t addr = frame->addr;
    frame->pending = 0;
    recomp_dispatch_once(addr);
    if (g_rte_pending) break;
    if (guard_frame != g_frame_count) { guard_frame = g_frame_count; guard = 0; }
    if (++guard > 1000000u) {
      fprintf(stderr, "recompiled tail-dispatch runaway at $%06X\n", addr);
      exit(2);
    }
  }
}
void recomp_call_func(RecompFuncPtr fn) {
  if (!fn) return;
  RecompTailFrame frame = {0, 0, g_recomp_tail_frame};
  g_recomp_tail_frame = &frame;
  fn();
  recomp_drain_tailcalls(&frame);
  g_recomp_tail_frame = frame.prev;
}
void recomp_call_addr(uint32_t addr) {
  RecompTailFrame frame = {0, 0, g_recomp_tail_frame};
  g_recomp_tail_frame = &frame;
  recomp_tail_call(addr);
  recomp_drain_tailcalls(&frame);
  g_recomp_tail_frame = frame.prev;
}
void call_by_address(uint32_t addr) { recomp_call_addr(addr); }
int g_split_sp_popped = 0;
