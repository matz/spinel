# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# A thread a caller has just woken still counts as idle until it runs, so
# an offloaded call queued in that moment must not count on it: the pool
# adds a thread unless an idle one is left over for the call. Otherwise the
# second call waits on the queue behind the first, and when the first is a
# long call that only the second would end (a lock wait and the holder's
# next statement), neither moves until the first gives up.
#
# One worker: the waiter thread queues gate_wait and gives the worker back,
# and the main thread queues gate_set at once, before the pool thread the
# waiter woke has run. The pool has one thread, idle, from the first call.
# With the call put behind gate_wait, gate_wait gives up after 1 s: 0. With
# a thread added for it, gate_set opens the gate at once: 1. The timeout
# only bounds a failing run; a passing one ends as soon as the gate opens.
ENV["SPINEL_WORKERS"] = "1"
module Gate
  ffi_source <<~C
    #include <unistd.h>
    static volatile int gate_open = 0;
    long gate_wait(long ms) {
      for (long i = 0; i < ms * 10; i++) {
        if (__atomic_load_n(&gate_open, __ATOMIC_ACQUIRE)) return 1;
        usleep(100);
      }
      return 0;
    }
    long gate_set(long v) { __atomic_store_n(&gate_open, (int)v, __ATOMIC_RELEASE); return v; }
  C
  ffi_func :gate_wait, [:long], :long, offload: true
  ffi_func :gate_set, [:long], :long, offload: true
end

Gate.gate_set(0)
sleep 0.05
waiter = Thread.new { Gate.gate_wait(1000) }
Thread.pass
Gate.gate_set(1)
p waiter.value
