# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# An ffi_func with offload: true runs on an offload OS thread, so a call that
# waits does not stop the other threads.
module Gate
  ffi_source <<~C
    #include <time.h>
    static volatile int gate_open;
    int gate_wait(int n) {
      struct timespec ts = { 0, 1000000L };
      while (!__atomic_load_n(&gate_open, __ATOMIC_ACQUIRE)) nanosleep(&ts, NULL);
      return n * 3;
    }
    void gate_set(void) { __atomic_store_n(&gate_open, 1, __ATOMIC_RELEASE); }
  C
  ffi_func :gate_wait, [:int], :int, offload: true
  ffi_func :gate_set, [], :void
end

waiter = Thread.new { Gate.gate_wait(14) }
opener = Thread.new { sleep 0.05; Gate.gate_set; :opened }
p opener.value
p waiter.value

# a :binstr answer keeps its length, and errno comes back from the call
module Bin
  ffi_source <<~C
    #include <string.h>
    #include <errno.h>
    extern __thread int sp_ffi_bin_len;
    static char out[8];
    const char *bin_here(void) { memcpy(out, "a\\0b\\0c", 5); sp_ffi_bin_len = 5; return out; }
    const char *bin_off(void) { memcpy(out, "a\\0b\\0c", 5); sp_ffi_bin_len = 5; errno = 7; return out; }
  C
  ffi_func :bin_here, [], :binstr
  ffi_func :bin_off, [], :binstr, offload: true
end
p Bin.bin_here.bytesize, Bin.bin_off.bytesize
p Bin.bin_here == Bin.bin_off
