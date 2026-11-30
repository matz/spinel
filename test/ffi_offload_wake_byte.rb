# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# An offloaded call that ends before its caller first looks at it must not
# leave its wake byte in the pipe. The next call on that pipe would read it
# at once and wait out its own call in sched_yield, holding the worker, so
# the other green threads on it (at one worker, all of them) would not run
# until that call returned. Once a byte is left, every later call leaves one
# too.
#
# The caller looks a moment after it queues the call, so an instant call
# rarely ends first. To make it happen within a few thousand calls, a
# SIGALRM every 20 us holds the calling thread for 150 us once per call,
# which lets the offload thread finish the call when the hold lands between
# the queueing and the look. Before the first Thread.new the program has one
# thread besides the offload threads, which block every signal, so the
# signal lands on the caller.
ENV["SPINEL_WORKERS"] = "1"
module Wake
  ffi_source <<~C
    #include <errno.h>
    #include <signal.h>
    #include <stdatomic.h>
    #include <string.h>
    #include <time.h>
    #include <sys/ioctl.h>
    #include <sys/stat.h>
    #include <sys/time.h>
    static atomic_int wake_started_flag, wake_released_flag;
    static volatile sig_atomic_t wake_armed;
    int wake_nap(int ms) {
      struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
      while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {}
      return ms;
    }
    /* Holds the thread the signal lands on for 150 us, once per wake_arm. */
    static void wake_hold(int sig) {
      (void)sig;
      if (!wake_armed) return;
      wake_armed = 0;
      struct timespec t0, t;
      clock_gettime(CLOCK_MONOTONIC, &t0);
      do clock_gettime(CLOCK_MONOTONIC, &t);
      while ((t.tv_sec - t0.tv_sec) * 1000000L + (t.tv_nsec - t0.tv_nsec) / 1000 < 150);
    }
    int wake_holds(int on) {
      struct sigaction sa;
      memset(&sa, 0, sizeof sa);
      sa.sa_handler = on ? wake_hold : SIG_IGN;
      sa.sa_flags = SA_RESTART;
      sigemptyset(&sa.sa_mask);
      if (on) sigaction(SIGALRM, &sa, NULL);
      struct itimerval it = { { 0, on ? 20 : 0 }, { 0, on ? 20 : 0 } };
      setitimer(ITIMER_REAL, &it, NULL);
      if (!on) sigaction(SIGALRM, &sa, NULL);
      return on;
    }
    int wake_arm(void) { wake_armed = 1; return 1; }
    /* Waits until wake_release is called; gives up after timeout_ms. */
    int wake_wait(int timeout_ms) {
      atomic_store(&wake_started_flag, 1);
      for (int waited = 0; waited < timeout_ms; waited++) {
        if (atomic_load(&wake_released_flag)) return 1;
        wake_nap(1);
      }
      return 0;
    }
    int wake_started(void) { return atomic_load(&wake_started_flag); }
    int wake_release(void) { atomic_store(&wake_released_flag, 1); return 1; }
    /* The pipes among the low descriptors, found once (again while there are none) and again every 1,000
       looks, so that a look after each call costs a few ioctls. */
    static int wake_fifos[64], wake_nfifos, wake_looks;
    int wake_pipes_holding_bytes(void) {
      if (wake_nfifos == 0 || wake_looks++ % 1000 == 0) {
        wake_nfifos = 0;
        for (int fd = 3; fd < 64; fd++) {
          struct stat st;
          if (fstat(fd, &st) == 0 && S_ISFIFO(st.st_mode)) wake_fifos[wake_nfifos++] = fd;
        }
      }
      int n = 0;
      for (int i = 0; i < wake_nfifos; i++) {
        int avail = 0;
        if (ioctl(wake_fifos[i], FIONREAD, &avail) == 0 && avail > 0) n++;
      }
      return n;
    }
  C
  ffi_func :wake_nap, [:int], :int, offload: true
  ffi_func :wake_wait, [:int], :int, offload: true
  ffi_func :wake_holds, [:int], :int
  ffi_func :wake_arm, [], :int
  ffi_func :wake_started, [], :int
  ffi_func :wake_release, [], :int
  ffi_func :wake_pipes_holding_bytes, [], :int
end

# Instant calls until a byte is left, looked for after each call: the next
# call can read a left byte together with its own and empty the pipe again.
Wake.wake_holds(1)
calls = 0
while Wake.wake_pipes_holding_bytes == 0 && calls < 10_000
  Wake.wake_arm
  Wake.wake_nap(0)
  calls += 1
end
Wake.wake_holds(0)

# The offloaded call below waits until a green thread releases it. With the
# worker free, the releaser runs while the call waits: 1. With the worker
# held, the releaser runs only after the call has given up: 0. The timeout
# only bounds a failing run; a passing one ends as soon as it is released.
releaser = Thread.new do
  while Wake.wake_started == 0
    sleep 0.001
  end
  Wake.wake_release
end
p Wake.wake_wait(2000)
releaser.join
