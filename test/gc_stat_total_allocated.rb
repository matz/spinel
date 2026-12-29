# spinel: int64
# GC.stat(:total_allocated_objects) counts cumulative GC allocations
before = GC.stat(:total_allocated_objects)
a = []
200.times { |i| a << [i] }
after = GC.stat(:total_allocated_objects)
p(before.is_a?(Integer) && before >= 0)
p(after - before >= 200)
p(GC.stat[:total_allocated_objects].is_a?(Integer) || GC.stat["total_allocated_objects"].is_a?(Integer))
# a Bignum sum allocates its result (sp_gc_alloc_nogc), which counts too
big = 1234567890123456789012345678901234567890
c = big
b0 = GC.stat(:total_allocated_objects)
100.times { |i| c = c + i + 1 }
p(GC.stat(:total_allocated_objects) - b0 >= 100)
p c
# pooled object and PolyArray reuse (under SPINEL_GC_SLAB=0) counts too
class GcStatPoolBox
  def initialize(v)
    @v = v
  end
  def val
    @v
  end
end
tmp = []
50.times { |i| tmp << GcStatPoolBox.new(i) }
tmp = nil
GC.start
p0 = GC.stat(:total_allocated_objects)
kept = []
50.times { |i| kept << GcStatPoolBox.new(i) }
p(GC.stat(:total_allocated_objects) - p0 >= 50)
ptmp = []
50.times { |i| ptmp << [i, "x"] }
ptmp = nil
GC.start
pa0 = GC.stat(:total_allocated_objects)
pkept = []
50.times { |i| pkept << [i, "x"] }
p(GC.stat(:total_allocated_objects) - pa0 >= 50)
p(kept.length + pkept.length)
