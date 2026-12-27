# A bare visibility word in a lambda or a proc of a class body sets the
# default for the defs after it when the lambda is called, wherever that is:
# through a method that answers its argument, a block, a stored Array.
def pass(v) = v
def give(v) = yield(v)
def vis(k, *ms)
  ms.map { |m| k.public_method_defined?(m) ? :pub : k.private_method_defined?(m) ? :pri : k.protected_method_defined?(m) ? :pro : :none }
end
class A1
  def a = 1
  w = pass(-> { private })
  def b = 2
  w.call
  def c = 3
  attr_accessor :d
  public
  def e = 5
  w.call
  def f = 6
  give(lambda { public }) { |v| v }.call
  def h = 9
end
p vis(A1, :a, :b, :c, :d, :d=, :e, :f, :h)
module M1
  LIST = [-> { private }, -> { protected }, -> { public }]
  LIST.each_with_index do |l, i|
    l.call if i == ARGV.size + 1
  end
  def a = 1
  LIST[2].call
  def b = 2
end
class A2
  include M1
  def go(o) = o.a
end
p vis(M1, :a, :b), A2.new.go(A2.new)
begin
  A2.new.a
rescue NoMethodError => e
  puts e.message
end
class A3
  def self.run(l) = l.call
  run(-> { private; 5 })
  def a = b
  def b = 2
  private def c = 3
  public def d = 4
  def self.s = 5
end
p vis(A3, :a, :b, :c, :d), A3.s
x = class A4
  pass(-> { private })
  def z = 1
end
p x, vis(A4, :z)
class A5
  L = pass(-> { private })
  def a = 1
end
A5::L.call
class A5
  def b = 1
end
p vis(A5, :a, :b)
class A6
  pass(-> { private }).call
  def a = 1
  define_method(:b) { 2 }
  alias c a
  def initialize = @x = 1
end
p vis(A6, :a, :b, :c, :initialize)
o = A6.new
[:a, :b, :c].each { |m| p((o.public_send(m) rescue $!.message)) }
class A7
  h = { k: give(lambda { protected }) { |v| v }.call }
  def f = 5
end
begin
  p A7.new.f
rescue NoMethodError => e
  puts e.message
end
