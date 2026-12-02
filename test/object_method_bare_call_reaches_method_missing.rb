# A bare call in a method every object has (a reopened Object or Kernel, a
# module Object includes) runs self's method_missing where self's class has
# one and nothing answers the name, and raises naming self elsewhere; the
# method itself is found on every receiver, not sent to method_missing.
class Base
  def method_missing(n, *a)
    n == :zz || n == :yy ? [:mm, n, a.size] : super
  end
  def respond_to_missing?(n, p = false) = n == :zz || super
end
class B < Base; end
class D; def zz(*a) = [:d_own, a.size]; end
class C; end

class Object
  def ov = zz
  def of = zz(1, 2)
  def os = self.zz
  def osend = send(:zz)
  def opub = public_send(:zz)
  def two = [zz, yy]
  def blk = [1].map { |x| zz }
  def tail(f) = f ? zz : :no
end
module Kernel
  def kv = zz
end
module G
  def gv = zz(3)
end
class Object; include G; end

def show
  p yield
rescue NameError => e
  p [e.class, e.message]
end

[B.new, D.new, C.new, 5, nil, "s"].each do |o|
  %i[ov of os osend opub two kv gv].each { |m| show { o.send(m) } }
end
show { B.new.blk }
show { B.new.tail(true) }
show { B.new.tail(false) }
show { C.new.tail(true) }
p B.new.respond_to?(:zz), C.new.respond_to?(:zz)
p [B.new, D.new].map(&:ov)
