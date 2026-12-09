# instance_exec and instance_eval with a block on a boxed receiver, where a
# class of the program defines the method itself and uses the block.

class Yielder
  def instance_exec(v) = yield(v)
  def instance_eval(&b) = [:own, b.call]
  def tag = :yielder
  def val = 7
end

class Wrapper
  def instance_exec(v)
    r = yield(v)
    [:wrapped, r]
  end
end

class Passer
  def instance_exec(*a, &b) = super(*a, &b)
  def instance_eval(&b) = super
  def tag = :passer
  def val = 8
end

class YSub < Yielder
  def tag = :ysub
end

module OwnExec
  def instance_exec(v) = [:mod, yield(v)]
end

class Mixed
  include OwnExec
end

class Plain
  def tag = :plain
  def val = 9
end

class Relay
  def initialize(t) = @t = t
  def instance_exec(v, &b) = @t.instance_exec(v, &b)
end

# the block's self at the top level
def fwd(o, v) = o.instance_exec(v) { |a| [a, self.class] }
[Yielder.new, Wrapper.new, Passer.new, YSub.new, Mixed.new, Plain.new, Relay.new(Plain.new), 5, "s", nil].each do |o|
  p fwd(o, 1)
end

def ev(o) = o.instance_eval { self.class }
[Yielder.new, Passer.new, Plain.new, "s"].each { |o| p ev(o) }

# a block that reads no self
def dbl(o, v) = o.instance_exec(v) { |a| a * 2 }
[Yielder.new, Wrapper.new, Passer.new, Plain.new].each { |o| p dbl(o, 4) }

# a block that counts in a local of its method
def count(o)
  n = 0
  r = o.instance_exec(3) { |a| n += 1; a * 10 }
  [r, n]
end
[Yielder.new, Passer.new, Plain.new].each { |o| p count(o) }

# the block's self in an instance method: calls, ivars, self held in a local
class Host
  def initialize = @n = 10
  def tag = :host
  def val = 1
  def go(o, v) = o.instance_exec(v) { |a| [a, tag, self.class] }
  def ivar(o, v) = o.instance_exec(v) { |a| a + (@n || 0) }
  def sum(o) = o.instance_exec(2) { |a| a + self.val }
  def str(o) = o.instance_exec(2) { |a| "#{a}#{val}" }
  def held(o) = o.instance_exec(2) { |a| x = self; x.val }
  def each_of(os) = os.map { |o| o.instance_exec(1) { |a| [a, self.class] } }
  def self.cls(o) = o.instance_exec(3) { |a| [a, self] }
end

h = Host.new
[Yielder.new, Passer.new, Plain.new].each do |o|
  p h.go(o, 1)
  p h.ivar(o, 1)
  p h.sum(o)
  p h.str(o)
  p h.held(o)
  r = Host.cls(o)
  p [r[0], r[1].class]
end
p h.each_of([Yielder.new, Plain.new, nil])

# a bare call in the block
def bare(o) = o.instance_eval { tag }
[Passer.new, Plain.new].each { |o| p bare(o) }
