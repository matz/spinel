# A singleton method defined again on one object: the calls before the
# second definition run the first body. They ran the last one.
o = Object.new
def o.foo = 1
p o.foo
def o.foo = 2
p o.foo
class K; def self.a = 1; def b = 1; end
p K.a, K.new.b
class K; def self.a = 2; def b = 2; end
p K.a, K.new.b
def K.a = 3
p K.a
def t = 1
p t
def t = 2
p t
q = Object.new
q.define_singleton_method(:w) { 1 }
p q.w
q.define_singleton_method(:w) { 2 }
p q.w
r = Object.new
class << r; def v = 1; end
p r.v
class << r; def v = 2; end
p r.v
# with arguments, under an `if`, and after a loop that defines it
xx = Object.new
def xx.hi(a) = "one #{a}"
p xx.hi(3)
if ARGV.empty?
  def xx.hi(a) = "two #{a}"
end
p xx.hi(4)
yy = Object.new
2.times do |i|
  p yy.v if i > 0
  def yy.v = :v
end
def yy.v = :last
p yy.v
# instance variables, class and is_a? are the object's, whichever body runs
class Ctr
  def initialize = @n = 1
  attr_accessor :n
  private def sec = 1
end
ct = Ctr.new
def ct.foo = "one #{@n}"
p ct.foo, ct.class, ct.is_a?(Ctr)
ct.n = 5
def ct.foo = "two #{@n}"
p ct.foo, ct.class, ct.instance_of?(Ctr)
def ct.foo = "three"
p ct.foo, ct.method(:foo).call, ct.send(:foo)
# a public definition over the class's private method, and over the object's own
def ct.sec = 2
p ct.sec
pr = Ctr.new
class << pr
  private def hid = 1
end
def pr.hid = 2
p pr.hid
# in a block that makes the object, and on a frozen one
2.times do
  z = Ctr.new
  def z.foo = 1
  p z.foo
  def z.foo = 2
  p z.foo
end
fr = Ctr.new
def fr.foo = 1
fr.freeze
begin
  def fr.foo = 2
rescue => e
  p e.class
end
p fr.foo
# operators, and to_s through interpolation
OP = Object.new
def OP.==(o) = 1
p OP == 1
def OP.==(o) = 2
p OP == 1
$g = Object.new
def $g.to_s = "x"
puts "#{$g}"
def $g.to_s = "y"
puts "#{$g}"
