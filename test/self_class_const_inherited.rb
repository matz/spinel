# self.class::X, self::X and const_get on self read the constant the class
# inherits, also where the class's lexical scope has another of the name.
X = :top
Y = :top_y

class Base
  X = :base
end

module Mixed
  Z = :mixed
end

module Outer
  X = :outer
  Y = :outer_y
  Z = :outer_z

  class Child < Base
    include Mixed
    def path = self.class::X
    def get = self.class.const_get(:X)
    def str = self.class.const_get("X")
    def mixed = [self.class::Z, self.class.const_get(:Z)]
    def lexical = [X, Y, Z]
    def defined = [defined?(self.class::X), self.class.const_defined?(:X)]
    def self.path = self::X
    def self.get = const_get(:X)
    def self.on_self = self.const_get(:X)
    def self.mixed = [self::Z, const_get(:Z)]
  end

  # a grandchild, and one that defines the name again
  class Grand < Child
  end

  class Own < Child
    X = :own
  end
end

[Outer::Child, Outer::Grand, Outer::Own].each do |k|
  o = k.new
  p [k, o.path, o.get, o.str, o.mixed, o.lexical, o.defined]
  p [k.path, k.get, k.on_self, k.mixed]
end

# with no constant of the name at the top level
class Holder
  W = :holder
  def get = self.class.const_get(:W)
end
class Heir < Holder; end
p Holder.new.get, Heir.new.get

class Plain < Base
  def get = self.class.const_get(:X)
end
p Plain.new.get

# Object's constant is found by const_get, as a last resort
class Last
  def get = self.class.const_get(:Y)
end
p Last.new.get

# const_get with inherit off does not reach Object
NI = :top
module Ni
  NI = :outer
  class Child
    def self.own = const_get(:NI, false)
  end
end
p((Ni::Child.own rescue $!.class))

# the modules of one include are searched as written
class IncBase; end
module IncA; T = :a; end
module IncB; T = :b; end
module IncOuter
  T = :inc_outer
  class Child < IncBase
    include IncA, IncB
    def a = self.class::T
    def self.b = const_get(:T)
    def self.c = self::T
  end
end
p IncOuter::Child.new.a, IncOuter::Child.b, IncOuter::Child.c, IncOuter::Child::T

# a class below BasicObject does not reach Object's constants
BO = :top_bo
class HasBo; BO = :other; end
class Bare < BasicObject
  def self.a = const_get(:BO)
  def self.b = self.const_get(:BO)
end
p((Bare.a rescue $!.class), (Bare.b rescue $!.class), HasBo::BO)

# const_get with inherit off and without it in one class
class Both; F = :both_base; end
module BothOuter
  F = :both_outer
  class BothFirst < Both
    def self.own = const_get(:F, false)
    def self.all = const_get(:F)
  end
  class BothSecond < Both
    def self.all = const_get(:F)
    def self.own = const_get(:F, false)
  end
end
BothOuter::BothFirst.own rescue nil
p BothOuter::BothFirst.all, BothOuter::BothSecond.all

# a name the program sets from outside is read when the method runs
class SetBase; SV = :base; end
class SetChild < SetBase
  def r = self.class::SV
end
p SetChild.new.r
SetChild.const_set(:SV, :set)
p SetChild.new.r
