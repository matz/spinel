# A send with a computed name and no receiver in a class or module body, or
# onto self in a class method, reaches what the class reaches as an object
# through Object: a top-level def, a reopened Object's or Kernel's method,
# beside its own class methods.
def tz(a = 0) = [:tz, a]
class Object
  def oz = [:oz, self]
end
module Kernel
  private def kz = [:kz, self]
end

class B
  def self.bz(a) = [:bz, a]
  t = [:tz, :oz, :kz][ARGV.size]
  p send(t), __send__([:oz].first), send([:kz].first)
  u = [:bz, :tz][ARGV.size]
  p send(u, 1)
end
module M
  t = [:tz].first
  p send(t, 2)
end
class A
  def self.c1(t) = send(t)
  def self.c2(t) = (public_send(t) rescue $!.message)
end
%i[tz oz kz].each { |n| p A.c1(n), A.c2(n) }
