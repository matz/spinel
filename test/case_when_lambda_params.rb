# A lambda in `when` is called with the subject, whatever parameters it takes
def int_or_nil(x) = x ? 5 : nil
k = 4
p(case 5 when -> { it > 3 } then 1 else 2 end)
p(case 5 when -> { _1 > 5 } then 1 else 2 end)
p(case "s" when -> { it.size == 1 } then 1 else 2 end)
p(case 5 when ->(*v) { v == [5] } then 1 else 2 end)
p(case "s" when ->(*v) { v == ["s"] } then 1 else 2 end)
p(case int_or_nil(false) when ->(*v) { v == [nil] } then 1 else 2 end)
p(case 5 when ->(v = 3) { v == 5 } then 1 else 2 end)
p(case 5 when ->(v, w = k) { v > w } then 1 else 2 end)
p(case "s" when ->(v, w = 2) { v * w == "ss" } then 1 else 2 end)
p(case 5 when ->(v, k: 3, **o) { v + k == 8 && o.empty? } then 1 else 2 end)
p(case 5 when ->(v, &b) { b.nil? } then 1 else 2 end)
p(case [1, 2] when ->((a, b)) { a + b == 3 } then 1 else 2 end)
p(case [1, 2] when ->(a, *r) { a == [1, 2] && r == [] } then 1 else 2 end)
p(case 5 when ->(v; q) { q = v; q == 5 } then 1 else 2 end)

begin
  p(case 5 when -> { true } then 1 else 2 end)
rescue ArgumentError => e
  puts e.message
end
begin
  p(case 5 when ->(v, w) { true } then 1 else 2 end)
rescue ArgumentError => e
  puts e.message
end
begin
  p(case 5 when ->(v, k:) { true } then 1 else 2 end)
rescue ArgumentError => e
  puts e.message
end
