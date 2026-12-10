def indexed(xs) = xs.each_with_index.find_all { |x, i| i > 0 }
def with_index(xs) = xs.map.with_index.find_all { |x, i| i > 0 }
def slices(xs) = xs.each_slice(1).find_all { |s| s[0] > 1 }
def chars(s) = s.each_char.find_all { |c| c > "a" }
def made = Enumerator.new { |y| y << 1; y << 2; y << 3 }.find_all { |v| v.odd? }
def lazy_first = (1..Float::INFINITY).lazy.find_all { |v| v % 3 == 0 }.first(2)
def pairs(h) = h.each.find_all { |k, v| v > 1 }

p indexed([1, 2]), indexed(1..2)
p with_index([1, 2])
p slices([1, 2])
p chars("ab")
p made
p lazy_first
p pairs({ a: 1, b: 2 })
