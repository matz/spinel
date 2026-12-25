# a prepended module's constant comes ahead of the superclass's
module Pre; P = :pre; end
class PreBase; P = :base; end
class PreChild < PreBase
  prepend Pre
  def path = self.class::P
  def self.sg = const_get(:P)
  def self.pt = self::P
end
p PreChild.new.path, PreChild.sg, PreChild.pt

# a prepend elsewhere does not change what the class reads
class Unrelated; prepend Comparable; end
class Far; Q = :far; end
module FarOuter
  Q = :far_outer
  class Child < Far
    def a = self.class::Q
    def self.b = const_get(:Q)
  end
end
p FarOuter::Child.new.a, FarOuter::Child.b
