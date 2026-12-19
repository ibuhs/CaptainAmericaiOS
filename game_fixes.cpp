// Captain America: Super Soldier, default.xex. Hooks into the translated code, added as the port
// needs them.
#include "cass_pch.h"

#include <rex/logging/log_category.h>

#include <sched.h>
#include <time.h>

#include <chrono>

// The XDK Direct3D library waits for the GPU (ring buffer space, fences, the swap) in loops that
// call sub_823E2698 until the GPU has caught up. The check looks for a GPU hang and returns 1 to
// keep waiting, and pauses with db16cyc instructions, which translate to nothing, so the render
// thread spun a host core (99-100% on the Mac at the title and in the prologue). A check that says
// "keep waiting" yields during the first millisecond of a wait, so short waits end as soon as the
// GPU catches up, and sleeps 0.1 ms at a time after that. The loops set their wait up inline, so a
// check that comes more than 2 ms after the previous one starts a new wait.
namespace {
using Clock = std::chrono::steady_clock;
thread_local Clock::time_point g_gpu_wait_started;
thread_local Clock::time_point g_gpu_wait_last;
}  // namespace

REX_EXTERN(__imp__sub_823E2698);
REX_HOOK_RAW(sub_823E2698) {
  __imp__sub_823E2698(ctx, base);
  if (ctx.r3.u32 == 0) {
    return;
  }
  const Clock::time_point now = Clock::now();
  if (now - g_gpu_wait_last > std::chrono::milliseconds(2)) {
    g_gpu_wait_started = now;
  }
  g_gpu_wait_last = now;
  if (now - g_gpu_wait_started < std::chrono::milliseconds(1)) {
    sched_yield();
  } else {
    const timespec pause = {0, 100000};
    nanosleep(&pause, nullptr);
  }
}
