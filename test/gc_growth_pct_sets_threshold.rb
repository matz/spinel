# spinel: not-cruby -- GC.stat["threshold"] and ["bytes"] are Spinel's own counters; CRuby has neither
# After a collection the next threshold is twice the bytes that survived.
# SPINEL_GC_GROWTH_PCT sets what it adds as a percentage of them instead: at
# 25 a program holding 20 MB collects when 5 MB more has been allocated, not
# 20 MB, as Go's GOGC=25 would.
#
# The collection controls are read again when the first Thread sizes the
# budget for the worker pool, which is how this program sets its own.
#
# Asserted as properties: the byte counts depend on the allocator's tuning.

ENV["SPINEL_WORKERS"] = "1"
ENV["SPINEL_GC_GROWTH_PCT"] = "25"
Thread.new { 1 + 1 }.join

keep = []
600.times { |i| keep << Array.new(4096, i * 1.0) }   # about 20 MB live
GC.start
st = GC.stat
room = st["threshold"] - st["bytes"]

# Twice the survivors would leave about 20 MB of room; 25% leaves about 5 MB.
p st["bytes"] > 16 * 1024 * 1024
p room <= st["bytes"] / 4 + 64 * 1024
p room >= st["bytes"] / 5

# Collection still happens against it, and the heap stays near the live set.
c0 = GC.stat["cycle"]
3000.times do
  a = Array.new(8192, 1.0)
  a[0] = 2.0
end
p GC.stat["cycle"] > c0
p GC.stat["bytes"] < st["bytes"] * 5 / 4 + 4 * 1024 * 1024

p keep.length
