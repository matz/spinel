# to_h of a value of any class, where a class of the program's has a to_h too: a Range, an Enumerator and nil answer
# Enumerable's and NilClass's own, not NoMethodError.
class Bag
  def to_h(*r) = [:bag, r]
end

def try = (p yield) rescue puts("#{$!.class}: #{$!.message}")
def send_to(t, m, *a, &b) = t.__send__(m, *a, &b)

values = [
  3..5, 3...3, 3.., nil..3, "a".."c", "b".."a", :a..:c, 1.5..2.5, 1..2.5, 1...0.5, 1.5..,
  [[1, 2], [3, 4]].each, [1, 2].each, [7, 8].each_with_index, [[1, 2, 3]].each,
  [[1, 2]], [1], { a: 1 }, { 1 => 2 }, nil, 7, Bag.new
]
values.each { |v| try { v.to_h } }
values.each { |v| try { v.to_h.size } }

try { send_to(3..5, :to_h) }
try { send_to(3...3, :to_h) }
try { send_to([[1, 2]].each, :to_h) }
try { send_to([[5, 6]], :to_h) }
try { send_to(Bag.new, :to_h) }
try { send_to(Bag.new, :to_h, 1) }
