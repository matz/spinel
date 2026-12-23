# spinel: int64
# A begin at the word's bottom is a begin, not a missing one.
low = (-9223372036854775807 - 1)..-9223372036854775806
begin; low.step(0) { }; rescue ArgumentError => e; p e.message; end
seen = []
low.step(1) { |x| seen << x }
p seen
# An exclusive Range that ends on its begin is empty at either end of the
# word too, and a walk down from the highest Integer stops at its end.
def walk(r, s)
  got = []
  r.step(s) { |x| got << x; break if got.size > 3 }
  got
end
lo = -9223372036854775807 - 1
hi = 9223372036854775807
p walk(lo...lo, 1), walk(lo...lo, 2), walk(lo...lo, -1), walk(lo..lo, 1), walk(lo..lo, -1), walk(lo...(lo + 1), 1)
p walk(hi...hi, 1), walk(hi...hi, -1), walk(hi..hi, 1), walk(hi..hi, -1), walk((hi - 1)...hi, 1)
top = []
((hi - 2)...).step(1) { |x| top << x; break if x == hi }
p top
p walk(1..5, 2), walk(5..1, -2), walk(5...1, -2), walk(1.., 3), walk(1.., -3)
