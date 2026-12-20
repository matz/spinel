# bind and unbind change the kind of the parent a boxed method returns.
class A
  def f = :parent
  def g = :other
end
class B < A
  def f = :child
  def g = :child
end
o = B.new
m = nil
m = B.instance_method(:f).bind(o) if ARGV.empty?
m = o.method(:g) unless ARGV.empty?
p m.super_method.owner
p m.super_method.class
n = nil
n = o.method(:f).unbind if ARGV.empty?
n = B.instance_method(:g) unless ARGV.empty?
p n.super_method.owner
p n.super_method.class
