# A module method that calls super, bound to an object of a class that mixes the module in, and include in class << obj
module P
  def two(a = 1) = super(a) + 10
end
module Q
  def two(a = 1) = super + 1000
end
class Base
  def two(a = 1) = a + 2
end
class C < Base
  include P
end
class D < C
  include Q
end
c = C.new
d = D.new
p P.instance_method(:two).bind_call(c), P.instance_method(:two).bind_call(c, 5), P.instance_method(:two).bind_call(d)
p Q.instance_method(:two).bind_call(d, 3), P.instance_method(:two).bind(d).call(7)
u = P.instance_method(:two)
p u.bind_call(c), u.bind(c).call(4), u.bind(c).super_method.call, u.bind(c).owner, u.bind(c).arity
b = u.bind(c)
p b.call, b.super_method.call
module N
  def one = super + 10
  def two = 2
  def three = :n
end
module M
  def two = :m
end
class B
  def one = 1
  def set(v) = @v = v
end
o = B.new
class << o
  include N
  def three = [:own, super]
end
class << o
  include M
end
p o.one, o.two, o.three, o.is_a?(N), B.new.one
@w = B.new
class << @w
  include N, M
end
p @w.two, @w.one
p Object.include?(N), B.include?(N), B.new.respond_to?(:two)
class Bk; def two(x = 0) = [:base, x]; end
module Pk; def two(x = 1) = [:p, super]; end
class Ck < Bk; end
class Ck; include Pk; end
begin
  Pk.instance_method(:two).bind_call(Ck.new, 1, 2)
rescue ArgumentError => e
  puts e.message
end
