# Raised and rescued again and again from the same two places. Every rescue
# in a debug build formats the backtrace of its raise, and the lines come
# from addr2line; an address answered once is answered from the runtime's
# table after that, so the loop takes milliseconds, not one addr2line start
# per raise (over 20 s on Linux; the bound is loose for atos on macOS,
# which loads the dSYM), and every backtrace of one place is the
# same as its first.
class NotFound < StandardError; end
def find(n)
  raise NotFound, "even" if n.even?
  [n].each { |v| raise NotFound, "odd #{v}" }
end
def lookup(n) = find(n)

first = {}
same = true
t = Process.clock_gettime(Process::CLOCK_MONOTONIC)
500.times do |i|
  begin
    lookup(i)
  rescue NotFound => e
    key = i % 2
    first[key] ||= e.backtrace
    same = false unless e.backtrace == first[key]
  end
end
ms = (Process.clock_gettime(Process::CLOCK_MONOTONIC) - t) * 1000
puts first[0]
puts first[1]
puts same ? "same" : "differ"
puts ms < 10_000 ? "fast" : "slow #{ms.round}ms"
