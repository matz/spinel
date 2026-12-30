# A block call on a class held as a value, in a block that is copied for it: a `&.` call asks for nil ahead of its
# arguments, a program's own method named as the compiler's helper is not taken for it, and the error of a class
# without the method keeps the call's arguments.
class Doc
  def self.map = [yield(1)]
  def self.inject(n) = yield(n, 10)
end
$hits = 0
def go(t, u) = t.map { u&.inject(($hits += 1; 0)) { |a, x| a + x } }
[[1, 2], Doc].each do |t|
  [nil, [3, 4], Doc].each { |u| p go(t, u), $hits }
end
def __cls_side_map_0(t, &b) = [:mine]
def nest(t, u) = t.map { u.map { |x| x } }
p nest([1, 2], [3]), nest(Doc, Doc), nest([1], Doc), __cls_side_map_0(1)
class Bare; end
def folded(t) = t.inject(5) { |a, x| a + x }
def sliced(t) = t.each_slice(2) { |a| p a }
class Doc
  def self.each_slice(n) = yield([n])
end
[[1, 2], Doc, Bare].each do |t|
  p folded(t)
  sliced(t)
rescue NoMethodError => e
  p e.message, e.args, e.name
end
begin
  sliced(Bare)
rescue NoMethodError => e
  p e.message, e.args, e.name
end
