# spinel: gc-stress
# GC.stat returns a Hash with Symbol keys, as in CRuby.
def total(stat) = stat[:total_allocated_objects]

s = GC.stat
p s.class
p s.keys.all?(Symbol)
p s.key?(:total_allocated_objects), s.key?("total_allocated_objects")
p s[:total_allocated_objects].is_a?(Integer)
p s["total_allocated_objects"]
p s.fetch(:heap_live_slots).is_a?(Integer)
p total(GC.stat) >= total(s)

GC.stat => { total_allocated_objects: Integer => n }
p n > 0

# the Hash belongs to the caller
s[:total_allocated_objects] = "replaced"
s["name"] = :value
p total(s), s["name"]
p total(GC.stat).is_a?(Integer)

# the key form reads the same statistic
before = GC.stat[:total_allocated_objects]
kept = Array.new(100) { |i| [i, i.to_s] }
p GC.stat(:total_allocated_objects) - before >= 100, kept.size
