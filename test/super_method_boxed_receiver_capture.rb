# x.method(:f).super_method where x may hold values of several types: the
# parent of the method the receiver's class has, by that class at run time.
class A
  def f(n) = n + 1
  def g = :ag
end
class B < A
  def f(n) = n + 2
end
class C < B
  def g = :cg
end
class D < C
  def f(n) = super * 10
end

x = B.new
x = 1 if ARGV.size > 99
p x.method(:f).super_method.call(1)
p x.method(:f).super_method.inspect.sub(/ \S+:\d+>/, ">")

[B.new, C.new, D.new, A.new].each do |o|
  v = o
  v = "s" if ARGV.size > 99
  sm = v.method(:f).super_method
  p [o.class, sm.nil?, sm && sm.call(1)]
end

y = D.new
y = 1 if ARGV.size > 99
p y.method(:f).super_method.super_method.call(1)
p y.method(:f).super_method.super_method.super_method

z = C.new
z = "s" if ARGV.size > 99
p z.method(:g).super_method.call
p z.method(:g).super_method.super_method
