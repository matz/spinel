# frozen_string_literal: true

st = GC.stat
p has_key: (st.key?(:total_allocated_objects) || st.key?("total_allocated_objects"))
val = st[:total_allocated_objects] || st["total_allocated_objects"]
p stat_val_ok: (val.is_a?(Integer) && val >= 0)

out = {}
ret = GC.stat(out)
out_val = out[:total_allocated_objects] || out["total_allocated_objects"]
p hash_arg: [ret.equal?(out), out.key?(:total_allocated_objects) || out.key?("total_allocated_objects"), out_val.is_a?(Integer)]

before = GC.stat(:total_allocated_objects)
a = []
200.times { |i| a << [i] }
after = GC.stat(:total_allocated_objects)
p before_ok: (before.is_a?(Integer) && before >= 0)
p delta_ok: (after - before >= 200)
# Monotonic across GC.start
GC.start
after_gc = GC.stat(:total_allocated_objects)
p monotonic: (after_gc >= after)

# a Bignum sum allocates its result, which counts too
big = 1234567890123456789012345678901234567890
c = big
b0 = GC.stat(:total_allocated_objects)
100.times { |i| c = c + i + 1 }
p bignum: [GC.stat(:total_allocated_objects) - b0 >= 100, c]

# GC.stat(nil), GC.stat with keywords, and the argument errors
sn = GC.stat(nil)
p stat_nil: [sn.class, sn.key?(:total_allocated_objects) || sn.key?("total_allocated_objects")]
kw = GC.stat(foo: 1)
p stat_kw: [kw.class, kw[:foo], kw.key?(:total_allocated_objects) || kw.key?("total_allocated_objects")]
[[{}, :total_allocated_objects], [1], [:nope], [{}.freeze]].each do |args|
  GC.stat(*args)
rescue => e
  p stat_err: [e.class, e.message]
end
