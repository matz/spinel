# A bare call in a module's own class method runs with the module as self:
# a name nothing defines raises NoMethodError naming the module, in a block
# too, and Object's and Kernel's methods run with the module as self. A
# class method a hook's class_eval defines runs on the includer.
module M
  def self.kf = go(3)
  def self.kb = [1].map { go(4) }
  def self.kv(x) = gone(x)
  def self.ok = here(5)
  def self.here(x) = [:here, x]
end
class Object
  def oo(x) = [:oo, self, x]
end
module O
  def self.kf = oo(6)
end
module Kernel
  def kk(x) = [:kk, self, x]
end
module K
  def self.kf = kk(7)
end
module E
  extend self
  def kf = go(8)
end
module P
  module Q
    def self.kf = go(10)
  end
end
class C
  def self.kf = go(11)
end
module H
  def self.included(base)
    base.class_eval do
      def self.who = nm
      def self.miss = gone(12)
    end
  end
end
class HC
  def self.nm = :hc
  include H
end
def show
  p yield
rescue NoMethodError => e
  p [e.class, e.message]
end
show { M.kf }
show { M.kb }
show { M.kv(1) }
show { M.ok }
show { O.kf }
show { K.kf }
show { E.kf }
show { P::Q.kf }
show { C.kf }
[M, O, K].each { |m| show { m.kf } }
show { HC.who }
show { HC.miss }
