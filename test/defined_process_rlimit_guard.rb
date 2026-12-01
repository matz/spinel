# A defined? guard on a Process::RLIMIT_* constant takes its false arm on a
# platform that lacks the constant (RLIMIT_SIGPENDING on macOS, RLIMIT_NPTS
# on Linux and macOS), and reads the constant where it exists.
v = defined?(Process::RLIMIT_SIGPENDING) ? Process::RLIMIT_SIGPENDING : nil
p v.nil? == !Process.const_defined?(:RLIMIT_SIGPENDING)
w = defined?(::Process::RLIMIT_NPTS) ? ::Process::RLIMIT_NPTS : :none
p w == :none || w.is_a?(Integer)
p((w == :none) == !Process.const_defined?(:RLIMIT_NPTS))
n = defined?(Process::RLIMIT_NOFILE) ? Process::RLIMIT_NOFILE : nil
p n.is_a?(Integer)
p defined?(::Process::RLIMIT_NOFILE)
s = defined?(Process::RLIM_SAVED_MAX) ? Process::RLIM_SAVED_MAX : nil
p s.nil? == !Process.const_defined?(:RLIM_SAVED_MAX)
