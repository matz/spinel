# A method of a reopened NilClass on a variable that is nil or an object
# whose class has no method of the name: the call has nil's answer
class NilClass
  def num = 7
  def flo = 1.5
  def sym = :none
  def str = "nil" + "!"
  def ary = [1, 2]
  def hsh = {a: 1}
  def yes = true
  def none = nil
  def add(a, b = 1, *c, k: 0) = [a, b, c, k]
  def +(other) = [:plus, other]
  def [](i) = [:at, i]
  def shared = :nil_shared
  def below = :nil_below
  private def closed = :closed
end

class Object
  def shared = :object_shared
end

class Thing
  def own = 1
end

class Under < Thing
  def below = :under
end

Pair = Struct.new(:a, :b)

class String
  def rest(*a) = [:rest, a]
end

def thing(i) = i > 0 ? Thing.new : nil
def under(i) = i > 0 ? Under.new : nil
def pair(i) = i > 0 ? Pair.new(1, 2) : nil
def string(i) = i > 0 ? "s" : nil

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{label}: #{e.message}"
end

def direct(o) = o.num

[0, 1].each do |z|
  o = thing(z)
  u = under(z)
  s = pair(z)
  v = string(z)
  try("rest") { v.rest(1) }
  try("sym") { o.sym }
  try("to_s") { o.sym.to_s + o.num.to_s }
  try("num") { o.num + 1 }
  try("flo") { o.flo * 2 }
  try("str") { o.str + "?" }
  try("ary") { o.ary.size }
  try("hsh") { o.hsh[:a] }
  try("yes") { o.yes ? 1 : 2 }
  try("none") { o.none.nil? }
  try("or") { o.sym || 3 }
  try("and") { o.sym && 4 }
  try("add") { o.add(1, 2, 3, k: 4) }
  try("add one") { o.add("a") }
  try("plus") { o + 1 }
  try("at") { o[5] }
  try("shared") { o.shared }
  try("below") { u.below }
  try("struct") { s.num - 1 }
  try("closed") { o.send(:closed) }
  try("send") { o.send(:num) + 2 }
  try("public_send") { o.public_send(:str).size }
  try("safe") { o&.num }
  try("local") { n = o.num; n += 1; n }
  try("if") { x = z == 0 ? o.num : "other"; x }
  try("case") { case o.sym when :none then "none" else "other" end }
  try("array") { [o.num, o.str] }
  try("interpolated") { "#{o.num} #{o.ary}" }
  try("direct") { direct(o) - 1 }
end

# the arguments' types reach nil's method, beside a call on a boxed nil
class NilClass
  def first_arg(a) = [:first, a]
  def second_arg(a) = [:second, a]
end

class Point
  attr_reader :x
  def initialize(x) = @x = x
end

def point(i) = i > 0 ? Point.new(4) : nil

boxed = [nil, 2][0]
p boxed.first_arg(:a), boxed.second_arg(1.5)
p thing(0).first_arg(5), string(0).second_arg("x"), point(0).second_arg(2)
[0, 1].each do |z|
  q = point(z)
  try("point") { q.num + 1 }
  try("point x") { q.x }
end
