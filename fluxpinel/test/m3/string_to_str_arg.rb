# A method of String that takes a String takes an object with a to_str
# too, as CRuby's implicit conversion. An object with no to_str is a
# TypeError, and == does not convert.

class C
  def to_str = "conv"
end
class N; end
class Bad
  def to_str = 1
end

def t
  yield
rescue TypeError, ArgumentError, NoMethodError => e
  "#{e.class}: #{e.message}"
end

c = C.new
p t { "a" + c }, t { +"a" << c }, t { (+"a").concat(c) }, t { (+"a").concat(c, c) }, t { (+"a").prepend(c) }
p t { (+"a").replace(c) }, t { (+"abc").insert(1, c) }, t { "a" * 2 + c }, t { "a".eql?(c) }, t { "conv" == c }
p t { "xconvx".index(c) }, t { "xconvx".include?(c) }, t { "xconvx".sub(c, "-") }, t { "xconvx".delete(c) }, t { "xconvx".count(c) }
p t { "a-b".split(c) }, t { "xconvx".tr(c, "-") }, t { "x".center(7, c) }, t { "x".ljust(7, c) }, t { "xconvx".start_with?(c) }
p t { "xconvx".partition(c) }, t { "abc".casecmp(c) }, t { "abc" <=> c }, t { "abc".squeeze(c) }, t { "xconvx".gsub(c, c) }
p t { "a" + N.new }, t { +"a" << N.new }, t { (+"a").concat(N.new) }, t { "a" + nil }, t { "a" + 1 }, t { +"a" << 97 }
p t { "a" + Bad.new }

s = +"a"
s += c
p s, s.class

# the object is asked once, and before the method runs
class Counted
  attr_reader :n
  def initialize = @n = 0
  def to_str = (@n += 1; "k")
end
k = Counted.new
p "a" + k, k.n, "xkx".include?(k), k.n

# Only candidates reached before the first match convert, even past four
# arguments. A converter can replace the receiver before the comparison.
k = Counted.new
p "keep".start_with?("k", k), "look".end_with?("k", k), k.n
p "look".end_with?("a", "b", "c", "d", k), k.n
class Declines
  def to_str = nil
end
p t { "x".start_with?(Bad.new) }, t { "x".end_with?(/x/) }
p t { "x".end_with?(Declines.new) }, t { "x".end_with?(N.new) }
p :key.start_with?("z", /k(e)/, k), $1, :key.end_with?("z", "y"), k.n
s = +"old"
arg = Object.new
arg.define_singleton_method(:to_str) { s.replace("new"); "ne" }
p s.start_with?(arg, nil), s

# A String subclass supplies bytes directly. A module replacing the
# constant does not give its includers String storage.
class Prefix < String
  def to_str = raise("unexpected conversion")
end
p "keep".start_with?(Prefix.new("k"))
Object.const_set(:String, Module.new)
class NamedAncestor
  include String
  def to_str = "ep"
end
p "keep".end_with?(NamedAncestor.new)
