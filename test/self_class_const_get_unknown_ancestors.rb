# self.class.const_get stays a call where the class bodies don't tell what the
# class's ancestors hold: a mixin from outside, a prepend, a hook, a constant
# of the singleton class, or a `||=` which writes nothing.
TA = :top

class P; end
module I1; A = :i1; end
P.include(I1)

class Q; end
module I2; B = :i2; end
Q.send(:include, I2)

class R; end
module I3; C = :i3; end
class R; prepend I3; end

class T; end
module H; def self.included(b) = b.include(H2); end
module H2; D = :h2; end
class T; include H; end

class U; end
class U; class << self; E = :singleton; end; end

class V; end
class V; TA ||= :mine; end

module Ou
  TA = :lexical
  class K1 < P
    def g = self.class.const_get(:A)
  end
  class K2 < Q
    def g = self.class.const_get(:B)
  end
  class K3 < R
    def g = self.class.const_get(:C)
  end
  class K4 < T
    def g = self.class.const_get(:D)
  end
  class K5 < U
    def g = self.class.const_get(:E)
  end
  class K6 < V
    def g = self.class.const_get(:TA)
  end
end
class S1 < Ou::K1; end

[Ou::K1, S1, Ou::K2, Ou::K3, Ou::K4, Ou::K5, Ou::K6].each do |k|
  p((k.new.g rescue $!.class))
end

# a mixin written in the body with a receiver, or through `send`
class Base7; X = :base; end
module M7; X = :mix; end
class K7 < Base7
  K7.include M7
  def g = self.class::X
end
class K8 < Base7
  send(:include, M7)
  def g = self.class::X
end
class K9 < Base7
  K9.send(:include, M7)
  def g = self.class::X
end
p K7.new.g, K8.new.g, K9.new.g
