# instance_variable_set, _get and _defined? with a literal name on a Class
# value: a class with the slot, one without it (the runtime map), and a
# write of another type into a typed class slot

module Concernish
  def self.extended(base)
    base.instance_variable_set(:@_dependencies, [])
  end

  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      true
    end
  end

  def included_block?
    instance_variable_defined?(:@_included_block)
  end
end

module Dep
  extend Concernish
end

class A
  @deps = [1]
  def self.deps = @deps
end

class B
end

def deps?(klass) = klass.instance_variable_defined?(:@deps)
def mark(klass) = klass.instance_variable_set(:@deps, [klass.name])

p deps?(A), deps?(B)
p mark(B)
p B.instance_variable_get(:@deps), deps?(B)
mark(A)
p A.deps
p Dep.instance_variable_get(:@_dependencies)
p Dep.append_features(Dep), Dep.instance_variable_get(:@_dependencies).size
p Dep.included_block?

class NilSlot
  @x = nil
  def self.clear = @x = nil
end

class LateSlot
  def self.late! = @x = nil
end

def hx(k) = k.instance_variable_defined?(:@x)

p hx(NilSlot), hx(LateSlot)
LateSlot.late!
p hx(LateSlot)
mark(LateSlot)
p hx(LateSlot), LateSlot.instance_variable_get(:@deps)

# a computed name reads the slot a literal write stored; a nil write
# through a Class-typed receiver is nil; a malformed literal name raises
class CompA
  @x = 1
  @flag = true
  def self.x = @x
  def self.flag = @flag
end
def comp_set(k) = k.instance_variable_set(:@x, 7)
def comp_flag(k, v) = k.instance_variable_set(:@flag, v)
def comp_bad(k) = k.instance_variable_set(:"@x\"y", 2)
def comp_bad_q(k) = k.instance_variable_defined?(:"@a-b")
comp_set(CompA)
ck = [CompA, Object][ARGV.size]
cn = ["@x", "@y"][ARGV.size]
p ck.instance_variable_get(cn), CompA.x, ck.instance_variable_get(:@x)
ck.instance_variable_set(:@x, 9)
p ck.instance_variable_get(cn), CompA.x
comp_flag(CompA, nil)
p CompA.flag, CompA.flag.nil?
comp_flag(CompA, false)
p CompA.flag
[-> { comp_bad(CompA) }, -> { comp_bad_q(CompA) }].each do |f|
  f.call
rescue NameError => e
  p e.class
end

# nil written through a Class-typed receiver into String, Array and Float
# class slots, and a String class slot read by literal and computed name
class NilSlots
  @s = "str"
  @a = [1, 2]
  @f = 1.5
  @t = "t"
  def self.s = @s
  def self.a = @a
  def self.f = @f
  def self.t = @t
end
def nil_s(k) = k.instance_variable_set(:@s, nil)
def nil_a(k) = k.instance_variable_set(:@a, nil)
def nil_f(k) = k.instance_variable_set(:@f, nil)
def get_t(k) = k.instance_variable_get(:@t)
def set_t(k, v) = k.instance_variable_set(:@t, v)
nil_s(NilSlots); nil_a(NilSlots); nil_f(NilSlots)
p NilSlots.s, NilSlots.a, NilSlots.f
tk = [NilSlots, Object][ARGV.size]
tn = ["@t", "@u"][ARGV.size]
p get_t(NilSlots), tk.instance_variable_get(tn)
set_t(NilSlots, "two")
p NilSlots.t, get_t(NilSlots), tk.instance_variable_get(tn)

# a computed-name set on a Class value whose class declares the slot stores
# into it: the computed read, the literal read and the class's own method
# return the value written
class SlotSet
  @x = 1
  @y = 2
  def self.x = @x
end
slot_k = [SlotSet, Object][ARGV.size]
slot_name = :@x
p slot_k.instance_variable_set(slot_name, 7)
p slot_k.instance_variable_get(slot_name)
p SlotSet.instance_variable_get(:@x)
p SlotSet.x
slot_k.instance_variable_set(:@z, 9)
slot_z = :@z
p slot_k.instance_variable_get(slot_z)
p slot_k.instance_variable_get(:@y)

# a computed-name write of another type widens the slot, so each read sees it
class SlotMixed
  @x = 1
  def self.x = @x
end
mix_k = [SlotMixed, Object][ARGV.size]
mix_n = [:@x, :@q][ARGV.size]
mix_k.instance_variable_set(mix_n, "str")
p [mix_k.instance_variable_get(mix_n), SlotMixed.x, SlotMixed.instance_variable_get(:@x)]
mix_k.instance_variable_set(mix_n, 2.5)
p [mix_k.instance_variable_get(mix_n), SlotMixed.x, SlotMixed.instance_variable_get(:@x)]
mix_k.instance_variable_set(mix_n, 7)
p [mix_k.instance_variable_get(mix_n), SlotMixed.x, SlotMixed.instance_variable_get(:@x)]
