# A block given to a reader Array, Hash and String leave unused, where a class
# of the program's own has a method of that name that yields: the builtin's
# reader ignores the block still, and the class's method runs it.
class B
  def size = yield
  def join(x="") = yield
  def include?(x) = yield
  def last = yield
  def reverse = yield
  def keys = yield
  def key?(x) = yield
  def upcase = yield
  def start_with?(x) = yield
  def to_a = yield
  def inspect = "B"
  def empty? = yield
  def compact = yield
  def dig(x) = yield
end
a = [1, nil, 3]
h = {a: 1}
s = "abc"
p a.size { 9 }, a.join("-") { 9 }, a.include?(3) { 9 }, a.last { 9 }, a.reverse { 9 }, a.to_a { 9 }, a.empty? { 9 }, a.compact { 9 }, a.dig(0) { 9 }
p h.size { 9 }, h.keys { 9 }, h.key?(:a) { 9 }, h.to_a { 9 }, h.empty? { 9 }, h.dig(:a) { 9 }
p s.size { 9 }, s.upcase { 9 }, s.reverse { 9 }, s.start_with?("a") { 9 }, s.empty? { 9 }, s.include?("b") { 9 }
def w(&b) = [1, 2].size(&b)
p w { 1 }, w
p B.new.size { 4 }, B.new.dig(1) { 5 }
