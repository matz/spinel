# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# An offloaded call that ends before its caller first looks at it must not
# leave its wake byte in the pipe. The next call on that pipe would read it
# at once and wait out its own call in sched_yield, holding the worker, so
# the other green threads on it (at one worker, all of them) would not run
# until that call returned. Once a byte is left, every later call leaves one
# too. The race is rare: instant calls, each followed by a look at the low
# descriptors, get there in about 100,000 calls on macOS arm64.
ENV["SPINEL_WORKERS"] = "1"
module Wake
  ffi_source <<~C
    #include <errno.h>
    #include <time.h>
    #include <sys/ioctl.h>
    #include <sys/stat.h>
    int wake_nap(int ms) {
      struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
      while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {}
      return ms;
    }
    int wake_pipes_holding_bytes(void) {
      int n = 0;
      for (int fd = 3; fd < 64; fd++) {
        struct stat st;
        int avail = 0;
        if (fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) continue;
        if (ioctl(fd, FIONREAD, &avail) == 0 && avail > 0) n++;
      }
      return n;
    }
  C
  ffi_func :wake_nap, [:int], :int, offload: true
  ffi_func :wake_pipes_holding_bytes, [], :int
end

calls = 0
while calls < 300_000 && Wake.wake_pipes_holding_bytes == 0
  Wake.wake_nap(0)
  calls += 1
end

t0 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
woke = [0.0]
sleeper = Thread.new { sleep 0.05; woke[0] = Process.clock_gettime(Process::CLOCK_MONOTONIC) - t0 }
sleep 0.01
p Wake.wake_nap(500)
sleeper.join
p woke[0] < 0.4
