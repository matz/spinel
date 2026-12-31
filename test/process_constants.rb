# Process.constants lists what Process holds.
names = Process.constants
p names.include?(:CLOCK_MONOTONIC), names.include?(:WNOHANG), names.include?(:Status), names.include?(:RLIMIT_NOFILE), names.include?(:NO_SUCH)
p names.uniq.size == names.size
p names.grep(/\APRIO_/).sort
clock = names.find { |n| n == :CLOCK_REALTIME }
p clock, Process.const_get(clock) == Process::CLOCK_REALTIME
p names.all? { |n| Process.const_defined?(n) }
