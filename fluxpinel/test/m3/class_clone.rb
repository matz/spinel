# clone and dup of a class and of a module of the program.
def short(a) = a.map { |x| x.to_s.sub(/0x\h+/, "") }

module Inc; def i = :i; def who = [:inc]; end
module Pre; def who = [:pre, super]; end
module Ext; def e = :e; end

class Base
  class << self
    attr_reader :subs
    def inherited(c)
      (@subs ||= []) << 1
      super
    end
  end
  def who = [:base]
end

class K < Base
  C = 1
  @@cv = 1
  @civ = [1]
  attr_accessor :a
  include Inc
  prepend Pre
  extend Ext
  class << self
    attr_accessor :civ
    def s = :s
    X = 2
  end
  def who = [:k, super]
  def c = C
  def cv = @@cv
  def nest = Module.nesting
  def set_a
    self.a = 5
    @b = 6
    [a, @b]
  end
  private def hidden = :h
  protected def prot = :p
  alias c_again c
end

before = Base.subs.size
k = K.clone
d = K.dup
p k.name, k == K, k.superclass, k.to_s[0, 8], Base.subs.size - before
p short(k.ancestors.take(5))
p short(k.singleton_class.ancestors.take(3))
o = k.new
p o.who, o.c, o.cv, o.i, o.set_a, o.is_a?(K), o.is_a?(Base), K.new.is_a?(k), o.class == k
p o.nest.map { |m| m == k }, o.c_again
p o.respond_to?(:hidden), o.respond_to?(:hidden, true), k.private_instance_methods(false).include?(:hidden)
p k.protected_instance_methods(false), d.new.who
p k.s, k.e, k.civ, k.civ.equal?(K.civ), k.instance_variables, k.singleton_class::X
p k::C, k.constants.sort, k.class_variables, k.instance_methods(false).sort, k.singleton_methods.sort

# the copy resolves against itself
k.send(:remove_const, :C)
k.const_set(:C, 2)
k.class_variable_set(:@@cv, 2)
p [o.c, o.cv], [K.new.c, K.new.cv]

# later changes to the source and to the copy stay apart
class K
  def later = 1
  def who = [:changed, super]
end
def K.s2 = 1
K.civ = 9
module Inc; def inc_later = :il; end
K.include(Module.new { def inc2 = 1 })
K.prepend(Module.new { def who = [:late_pre, super] })
p k.method_defined?(:later), k.new.who, k.respond_to?(:s2), k.civ, o.inc_later, k.method_defined?(:inc2)
p K.new.who
class << k; def s = :copy_s; end
p k.s, K.s
p o.who
k.prepend(Module.new { def who = [:copy_pre, super] })
p o.who, K.new.who
k.class_eval { def who = [:copy_k, super] }
p o.who, K.new.who
k.send(:remove_method, :who)
p o.who
k.include(Module.new { def only_copy = 1 })
p o.only_copy, K.method_defined?(:only_copy)

# a subclass of the copy
sub = Class.new(k) { def who = [:sub, super] }
p sub.new.who, sub.superclass == k, sub.new.c, sub.s, sub.ancestors.include?(Inc)
Named = k
p k.name, k.to_s, o.inspect[0, 8]

# clone keeps the frozen state, dup does not
K.freeze
p K.clone.frozen?, K.dup.frozen?, K.clone(freeze: false).frozen?, K.clone(freeze: true).frozen?, d.clone(freeze: true).frozen?

# initialize_copy of the class
class Hooked
  class << self
    attr_accessor :note
    def initialize_copy(src)
      super
      @note = "from #{src}"
    end
  end
  self.note = "orig"
end
p Hooked.clone.note, Hooked.dup.note, Hooked.note

# prepend without include, a prepend into a module of the source
class P
  prepend Pre
  def who = [:pp]
end
pc = P.clone
p pc.new.who
module Pre; def pre_later = 1; end
p pc.new.pre_later, short(pc.ancestors.take(2))
pc2 = pc.clone
p pc2.new.who, short(pc2.ancestors.take(2))

# a module
module M
  X = 1
  @v = 2
  def a = X
  def self.b = 3
  module_function
  def c = 4
end
m = M.clone
p m.name, m.class, m.instance_methods(false).sort, m.singleton_methods.sort, m.b, m.c, m::X, m.instance_variables
host = Object.new.extend(m)
p host.a, host.is_a?(M), host.is_a?(m)
m.send(:remove_const, :X)
m.const_set(:X, 8)
p host.a, M::X
module M; def later = 1; end
p m.method_defined?(:later)
pm = Module.new do
  prepend Pre
  def who = [:mod]
end
pmc = pm.dup
p Object.new.extend(pmc).who, short(pmc.ancestors.take(2))

p((K.singleton_class.clone rescue [$!.class, $!.message]))
p((K.clone(1) rescue $!.class))

# constants of a singleton method and of a body of `class << self`, copies of copies
class Q
  Y = 1
  def self.y = Y
  def self.n = Module.nesting
  def iy = Y
  class << self
    Z = 1
    def z = Z
    def zy = Y
    def zn = Module.nesting
  end
  define_method(:dm) { self.class::Y }
end
q = Q.clone.clone
q.send(:remove_const, :Y)
q.const_set(:Y, 2)
q.singleton_class.send(:remove_const, :Z)
q.singleton_class.const_set(:Z, 2)
p q.y, q.z, q.zy, q.new.iy, q.new.dm, Q.y, Q.z, Q.new.iy
p q.n == [Q], q.zn.size, q.zn[0] == q.singleton_class, q.zn[1] == Q
module Mm; Y = 1; def self.y = Y; def iy = Y; end
mm = Mm.clone
mm.send(:remove_const, :Y)
mm.const_set(:Y, 2)
p mm.y, Object.new.extend(mm).iy

class Own
  def self.clone = :mine
  def self.dup(a) = a
end
p Own.clone, Own.dup(2)

# initialize_copy and its kin that a reopened Class, Module or Object defines
class Class; def initialize_copy(o) = (puts "class hook"; super); end
class CopyMe; end
CopyMe.clone; CopyMe.dup
class Module; def initialize_dup(o) = (puts "mod dup"; super); def initialize_clone(o, **) = (puts "mod clone"; super); end
module CopyMod; end
CopyMod.dup; CopyMod.clone
class Object; def initialize_copy(o) = (puts "obj"; super); end
p CopyMe.clone.class
