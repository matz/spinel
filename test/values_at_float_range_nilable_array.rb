# values_at with a Float Range on an Array a local that may be nil holds:
# the ends are offsets truncated, as on a typed Array.
b = [10, 20, 30, 40, 50]
b = nil if ARGV.size > 99
p b.values_at(0.5..1.5)
p b.values_at(4, (0.5..1.5), 3)
p b.values_at(0.5...2.0)
p b.values_at(3.9..)
p b.values_at(..1.2)
p b.values_at(-2.5..-1.0)
p b.values_at(3.0..7.5)
begin
  p b.values_at(-9.0..1.0)
rescue RangeError => e
  p e.message
end
