# --poll-hook: a counted poll at each safe point of a program with no
# threads calls the program's sp_poll_hook every SPINEL_POLL_EVERY polls.
# The hook here counts its calls; a pure loop (one poll per 1024 passes: it runs in chunks) and a loop that
# allocates reach it; a recursion with no loop does not (the ticks are at
# loop back-edges only). Run by tools/poll_hook_test.sh with
# SPINEL_POLL_EVERY=1000 (built with --poll-hook: CRuby has no hook, and
# the counts print as "some" or "none").
module Hook
  ffi_source <<~'C'
    extern void (*sp_poll_hook)(void);
    static long sp_test_hook_calls;
    static void sp_test_hook(void) { sp_test_hook_calls++; }
    void sp_test_hook_install(void) { sp_poll_hook = sp_test_hook; }
    long sp_test_hook_take(void) { long n = sp_test_hook_calls; sp_test_hook_calls = 0; return n; }
  C
  ffi_func :sp_test_hook_install, [], :void
  ffi_func :sp_test_hook_take, [], :long
end

def spin(n)
  x = 0
  t = 0
  while t < n
    x += 1
    t += 1
  end
  x
end

def build(n)
  a = []
  n.times { |i| a << i.to_s }
  a.size
end

def depth(n) = n == 0 ? 0 : 1 + depth(n - 1)

def report(label, value)
  n = Hook.sp_test_hook_take
  puts "#{label}: #{value} #{n >= 1 ? "some" : "none"}"
end

Hook.sp_test_hook_install
Hook.sp_test_hook_take
report("spin", spin(5_000_000))
report("build", build(20_000))
report("depth", depth(5_000))
report("idle", 1 + 1)
