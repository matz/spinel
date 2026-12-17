# A Method of min or max called with a count and a block: the wrapper's
# block lane `__bam_r.max(n, &__bam_b)` is made after the lowerings ran,
# and max(n) { cmp } is served by the comparator's sort the enum-chain
# lowering writes, so the call found no method (NoMethodError).
a = [1, 2, 3]
mx = a.method(:max)
p mx.call(2) { |x, y| y <=> x }
mn = a.method(:min)
p mn.call(2) { |x, y| y <=> x }
# sites of different counts: the wrapper takes a rest
v = [5, 1, 4].method(:max)
p v.call(2) { |x, y| y <=> x }
p v.call { |x, y| y <=> x }
p v.call(1)
p v.call
r = (1..5).method(:min)
p r.call(2) { |x, y| y <=> x }
# a negative count raises before the comparator runs, written or through a Method
begin
  [1, 3, 2].max(-1) { raise "comparator ran" }
rescue => e
  p [e.class, e.message]
end
begin
  mx.call(-1) { raise "comparator ran" }
rescue => e
  p [e.class, e.message]
end
begin
  v.call(-2) { raise "comparator ran" }
rescue => e
  p [e.class, e.message]
end
