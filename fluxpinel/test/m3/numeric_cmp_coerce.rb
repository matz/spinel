# <=> of a number asks the #coerce of an object of the program, as the other
# operators do. Comparable#clamp asks <=>, so a number can be a bound.

def t(name)
  print name, ": "
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message.gsub(/0x\h+/, "X")}"
end
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> (o.is_a?(V) ? o.n : o)
  def coerce(o) = [V.new(o), self]
  def inspect = "V#{n}"
end
class No; end
class NilPair; def coerce(o) = nil; end
class Bad; def coerce(o) = 5; end
class Short; def coerce(o) = [1]; end
class Boom; def coerce(o) = raise(KeyError, "boom"); end
class Priv; private def coerce(o) = [o, 2]; end
class Same; def coerce(o) = [o, o]; end

numbers = [1, 1.5, 1r / 2, Complex(1, 0), 1 << 80]
[V.new(3), No.new, NilPair.new, Bad.new, Short.new, Boom.new, Priv.new, Same.new].each do |o|
  numbers.each { |x| t("#{x.class} <=> #{o.class}") { x <=> o } }
end
[No.new, NilPair.new].each do |o|
  t("1 > #{o.class}") { (1 > o) rescue $!.message.sub(/#<\w+:X?\h*[^>]*>/, "obj") }
end
t("other operands") { [1 <=> "a", 1.5 <=> nil, 1 <=> :a, Complex(1, 1) <=> 2, 1 <=> [1]] }
t("send") { [1.send(:<=>, V.new(3)), 1.public_send(:<=>, V.new(3)), 1.method(:<=>).call(V.new(3))] }
t("in a block") { [1, 2.0].map { |x| x <=> V.new(1) } }

[1, 1.0, 1r, -(1 << 80)].each do |lo|
  hi = V.new(1 << 90)
  t("#{lo.class} lower bound") { [V.new(5).clamp(lo, hi).n, V.new(0).clamp(lo, hi), V.new(5).clamp(lo, V.new(3)).n] }
end
t("a raise of coerce") { V.new(5).clamp(1, Boom.new) }

[nil, true, false, 3, "s", V.new(1)].each do |a|
  t("1.clamp(#{a.inspect})") { 1.clamp(a) }
  t("1.5.clamp(#{a.inspect})") { 1.5.clamp(a) }
  t("Bignum clamp(#{a.inspect})") { (1 << 80).clamp(a) }
  t("Rational clamp(#{a.inspect})") { (1r / 2).clamp(a) }
  t("a boxed receiver, #{a.inspect}") { [1, "s"].first.clamp(a) }
end

t("bad value for range") { (1..V.new(3)).include?(2) }
t("max and sort") { [[1, V.new(3)].max.n, [V.new(3), 1, 2.5].sort.map(&:inspect)] }

# a number clamps by the values that the Range holds
class Range
  def begin = raise("own begin")
  def end = raise("own end")
  def exclude_end? = raise("own exclude_end?")
end
t("a reopened Range") { [5.clamp(1..3), 0.5.clamp(1.0..3.0), (7r / 1).clamp(1..3)] }

# NaN is unordered before any coerce; an infinite Float asks infinite? first
class Inf
  def initialize(v) = @v = v
  def infinite? = @v
  def coerce(o) = [o, 2]
end
t("NaN") { [Float::NAN <=> Boom.new, Float::NAN <=> Same.new, Float::NAN <=> Priv.new] }
t("a NaN range") { (Float::NAN..Same.new) }
t("infinite?") { [Float::INFINITY <=> Inf.new(1), Float::INFINITY <=> Inf.new(nil), -Float::INFINITY <=> Inf.new(-1),
                  -Float::INFINITY <=> Inf.new(1), Float::INFINITY <=> Inf.new(false)] }

# the TypeError names the class, past a singleton class
with_method = Object.new
def with_method.x = 1
[with_method, Object.new.extend(Comparable)].each do |o|
  [1, 1.5, 1r, 1 << 80].each { |x| t("#{x.class} clamp of a singleton") { x.clamp(o) } }
  t("an object clamp of a singleton") { V.new(1).clamp(o) }
end
