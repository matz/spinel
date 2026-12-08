# An integer unit keeps every bit of the count on a 32-bit target, where
# epoch milliseconds (41 bits) do not fit the machine word.
# spinel: wasm
ms = Process.clock_gettime(Process::CLOCK_REALTIME, :millisecond)
p ms > 1_700_000_000_000
p ms.class
us = Process.clock_gettime(Process::CLOCK_REALTIME, :microsecond)
p us / 1000 >= ms
ns = Process.clock_gettime(Process::CLOCK_REALTIME, :nanosecond)
p ns / 1_000_000 >= ms
s = Process.clock_gettime(Process::CLOCK_REALTIME, :second)
p s >= ms / 1000
p Time.at(ms / 1000, ms % 1000, :millisecond).year >= 2026
unit = [:millisecond].first
p Process.clock_gettime(Process::CLOCK_REALTIME, unit) >= ms
p Process.clock_gettime(Process::CLOCK_MONOTONIC, :millisecond) >= 0

def now_ms = Process.clock_gettime(Process::CLOCK_REALTIME, :millisecond)

class Stamp
  def initialize = @at = now_ms
  attr_reader :at
end
p Stamp.new.at >= ms
