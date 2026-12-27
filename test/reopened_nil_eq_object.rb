# NilClass's == on a variable that holds nil or an object, beside the
# object's own ==, where the two return values of different types.
class NilClass
  def ==(o) = o.to_s == "none" ? 5 : nil
end
class Plain; end
class Own
  def ==(o) = o == "own"
end
class Three
  def ==(o) = 3
end
class Same
  alias == equal?
end
Pair = Struct.new(:a)
class Holder
  def initialize(v) = @v = v
  def same = @v == "none"
end

def plain(x) = x == "none"
def own(x) = x == "none"
def three(x) = x == "none"
def same(x) = x == "none"
def pair(x) = x == Pair.new(1)
p plain(nil), plain(Plain.new)
p own(nil), own(Own.new)
p three(nil), three(Three.new)
p same(nil), same(Same.new)
p pair(nil), pair(Pair.new(1)), pair(Pair.new(2))
p Holder.new(nil).same, Holder.new(Plain.new).same

x = ARGV.empty? ? Own.new : nil
p x == "own", x != "own"
puts(x == "none" ? "none" : "other")
y = ARGV.empty? ? nil : Three.new
p y == "none", y == "other"

# An Array on the right, and one that may be nil
v = ARGV.empty? ? [1] : nil
def pick(q) = q ? Plain.new : nil
def pick3(q) = q ? Three.new : nil
a = pick(ARGV.empty?)
b = pick3(ARGV.empty?)
n = pick(!ARGV.empty?)
p a == [1], a != [1], a == ["a"], a == [], a == v, a != v
p b == [1], b != [1], b == v, b != v
p n == [1], n != [1], n == v, n != v
