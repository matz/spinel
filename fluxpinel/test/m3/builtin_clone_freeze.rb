class A < Array
  def initialize_clone(o, freeze: nil) = (puts "ic #{freeze.inspect}"; super)
end
a = A.new([1])
[nil, true, false].each do |f|
  c = f.nil? ? a.clone : a.clone(freeze: f)
  p [c.class, c.frozen?]
end
a.freeze
p a.clone.frozen?, a.clone(freeze: false).frozen?
p "z".clone(freeze: true).frozen?, "z".clone(freeze: false).frozen?
p [1].clone(freeze: true).frozen?, {a: 1}.clone(freeze: true).frozen?
class S < String; end
s = S.new("x")
def s.hi = "hi"
p s.clone.hi, (s.dup.hi rescue "nodup")
p s.clone(freeze: true).frozen?
class H < Hash
  def initialize_clone(o, freeze: nil) = (puts "hc #{freeze.inspect}"; super)
end
h = H.new; h[1] = 2
p h.clone(freeze: true).frozen?, h.clone(freeze: false).frozen?

# the builtin frozen flag and freezing decide a clone's state; the clone's singleton methods are a copy; the default
# copy hooks end in the builtin initialize_copy
class FakeFrozen < Array
  def frozen? = false
end
ff = FakeFrozen.new([1]).freeze
c = ff.clone
begin; c << 2; puts "mutable"; rescue FrozenError; puts "frozen"; end

class NoFreeze < Array
  def freeze = self
end
nf = NoFreeze.new([1])
c = nf.clone(freeze: true)
begin; c << 2; puts "mutable"; rescue FrozenError; puts "frozen"; end
class NoFreezeH < Hash
  def freeze = self
end
begin; NoFreezeH.new.clone(freeze: true)[1] = 2; puts "mutable"; rescue FrozenError; puts "frozen"; end
class NoFreezeS < String
  def freeze = self
end
begin; NoFreezeS.new("a").clone(freeze: true) << "b"; puts "mutable"; rescue FrozenError; puts "frozen"; end

a = [1, 2]
def a.hi = :old
c = a.clone
def a.hi = :new
p [a.hi, c.hi]
s = +"str"
def s.hi = :old
t = s.clone
def s.hi = :new
p [s.hi, t.hi]

class HookA < Array
  def initialize_dup(o)
    self[0] = 9
    super
  end
end
p HookA.new([1]).dup
class HookC < Array
  def initialize_clone(o, freeze: nil)
    self[0] = 9
    super
  end
end
p HookC.new([1, 2]).clone
class HookH < Hash
  def initialize_dup(o)
    self[:z] = 1
    super
  end
end
p HookH.new.merge!(a: 1).dup
class HookS < String
  def initialize_dup(o)
    self << "!"
    super
  end
end
p HookS.new("s").dup

# a clone of an Array subclass instance whose singleton class has prepends: the singleton class of the clone follows the
# source's, so a method the source defines later is found
module PmA; def tag = [:pm, super]; end
class ArrT < Array; def tag = :arr; end
src = ArrT.new([1])
src.singleton_class.prepend(PmA)
cl = src.clone
src.singleton_class.class_eval { def tag = :redef }
def src.late = 1
p cl.tag, cl.respond_to?(:late), cl.singleton_class.superclass
cl2 = cl.clone
p cl2.tag, cl2.singleton_class.ancestors.take(3).map { |x| x.to_s.sub(/0x\h+/, "X") }
