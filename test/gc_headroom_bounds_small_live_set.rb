# spinel: not-cruby -- GC.stat["threshold"] and ["bytes"] are Spinel's own counters; CRuby has neither
# SPINEL_GC_HEADROOM_KB bounds the threshold at the survivors plus the
# headroom, also when fewer bytes survive than the headroom allows. A sweep
# that freed little (under a quarter of the heap) sets the threshold at twice
# the bytes before it, and with a live set under the headroom nothing capped
# that: here 3 MB live and 0.8 MB of garbage left 4.6 MB of room against a
# 4 MB headroom. On a small fixed heap that doubling is the whole heap.
#
# See gc_headroom_caps_threshold.rb for how the program sets its own controls.
# Asserted as properties: the byte counts depend on the allocator's tuning.

ENV["SPINEL_WORKERS"] = "1"
ENV["SPINEL_GC_HEADROOM_KB"] = "4096"
Thread.new { 1 + 1 }.join

keep = []
90.times { |i| keep << Array.new(4096, i * 1.0) }   # about 3 MB live
GC.start
live = GC.stat["bytes"]

# About 0.8 MB of garbage: under the room the last collection left, so no
# collection runs before GC.start, and under a quarter of the heap.
25.times do |i|
  a = Array.new(4096, i * 1.0)
  a[0] = 2.0
end
GC.start
st = GC.stat

p live < 4096 * 1024
p st["bytes"] < live + 512 * 1024
p st["threshold"] - st["bytes"] <= 4096 * 1024

p keep.length
