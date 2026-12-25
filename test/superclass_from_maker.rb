# A superclass that a method call returns, where the method builds the class
# with Class.new or names it.
module Delegation
  LIMIT = 3
  class Base
    def d = "d"
    def initialize(v = nil) = @v = v
  end
  def self.make(k)
    klass = Class.new(Base)
    klass.define_method(:target) { k }
    klass
  end
  def self.with_block(k, tag)
    Class.new(Base) do
      attr_reader :v
      define_method(:tag) { tag }
      define_method(:pair) { |x| [k, x, LIMIT] }
      def limit = LIMIT
      def self.build(x) = new(x)
    end
  end
  def self.plain = Class.new(Base)
  def self.same = Base
  def self.pick(k) = k
  class << self
    def evaled(k)
      c = Class.new(Base)
      c.class_eval do
        def ev = [d, LIMIT]
        define_method(:arg) { k }
      end
      c.module_eval("def txt(a) = [a, d]")
      c.include(Comparable)
      c.attr_accessor(:note)
      c
    end
  end
end
class Serialized < Delegation::make(String)
  def d = super + "!"
end
class A < Delegation.with_block(Integer, :a)
  def pair(x) = super + [:sub]
end
class B < Delegation.with_block(Integer, :a); end
class C < Delegation.plain; end
class D < Delegation.same; end
class E < Delegation.pick(Delegation::Base); end
class F < Delegation.evaled(Hash); end

s = Serialized.new
p s.d, s.target
a = A.new(4)
p a.tag, a.pair(5), a.limit, a.v, A.build(6).v, a.d
p A.superclass == B.superclass, A.superclass == A.superclass, B.new.pair(1)
p A.superclass.name, A.superclass.superclass, A.superclass.instance_methods(false).sort
p C.new.d, C.superclass.name, C.superclass.superclass, D.superclass, E.superclass
f = F.new
f.note = 8
p f.ev, f.arg, f.txt(2), f.note, F.include?(Comparable), F.superclass.include?(Comparable)
p A.ancestors.size - Delegation::Base.ancestors.size, A.ancestors[0], A.ancestors[2]
p a.is_a?(Delegation::Base), A < Delegation::Base, a.class, A.superclass.to_s.start_with?("#<Class:0x")

# the hook runs for the class the call makes, then for the subclass
class Hooked
  LOG = []
  def self.inherited(k)
    LOG << [k.name, k.superclass.name]
    super
  end
end
module Hooks
  def self.make = Class.new(Hooked) { def h = 1 }
end
class HA < Hooks.make; end
class HB < Hooks.make; end
p Hooked::LOG, HA.new.h

# extend self, module_function, a private maker called on self, a top-level one
module Ext
  extend self
  def make(k) = Class.new(k) { def x = d * 3 }
end
module Fn
  module_function
  def make(n) = Class.new { define_method(:n) { n } }
end
module Own
  class Root; def r = :r; end
  def self.make = Class.new(Root)
  private_class_method :make
  class Sub < make; end
end
def top_maker(k) = Class.new(k) { def t = :t }
class XA < Ext.make(Delegation::Base); end
class FA < Fn.make(7); end
class TA < top_maker(Delegation::Base); end
module Inner
  class TB < top_maker(Delegation::Base); end
end
p XA.new.x, FA.new.n, Own::Sub.new.r, TA.new.t, TA.new.d, Inner::TB.new.t

# written in the header itself
class Direct < Class.new(Delegation::Base) { def q = d * 2 }; end
class Bare < Class.new { def q = 1 }; end
p Direct.new.q, Bare.new.q, Direct.superclass.name

# a block's constants are those of the place it is written in, a path on a
# value that value's
X = :top
class Holder; X = :base; end
module Scoped
  X = :scoped
  def self.make = Class.new(Holder) { def x = X; def v = self.class::X }
end
class PA < Class.new(Holder) { p X; def x(a = X) = [a, X, "#{X}", self.class::X]; def self.s = X }; end
class PB < Scoped.make; end
p PA.new.x, PA.s, PB.new.x, PB.new.v

# the local is nil to the block Class.new runs, and the class to its methods
class Early; end
module Own2
  def self.make
    k = Class.new(Early) do
      @w = k
      define_method(:me) { k }
    end
    k
  end
end
class TE < Own2.make; end
p TE.superclass.instance_variable_get(:@w), TE.new.me == TE.superclass

# a visibility word of the block ends with it
module Own3
  def self.make
    k = Class.new(Early) do
      def shown = hidden
      self.private
      def hidden = 5
    end
    k.attr_reader :v
    k
  end
end
class TF < Own3.make; end
p TF.new.v, TF.new.shown, TF.private_method_defined?(:hidden)
