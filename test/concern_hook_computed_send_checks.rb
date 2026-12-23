# Computed send checks around Concern hooks: Concern without self.extended,
# interpolated sends barred for extended, multiple helpers promoted across
# hooks, receiver mutation in arg 0, ConstantPathNode single evaluation, and
# nested forwarding defs.
module SimpleConcern
  def append_features(base)
    super
    base.class_eval(&@_simple_block) if instance_variable_defined?(:@_simple_block)
  end

  def included(base = nil, &block)
    if base.nil?
      @_simple_block = block
    else
      super
    end
  end
end

module DepConcern
  def self.extended(base)
    base.instance_variable_set(:@_dependencies, [])
  end

  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include(dep) }
      super
      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    end
  end

  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

class Dummy
  def ping(x = 0) = x + 1
  def extended(_) = :dummy
  def included(&b) = b ? b.call : :dummy
end

class Calc
  def add(a, b) = a + b
end

class ForwardWrap
  def initialize(t) = @t = t
  def outer(...)
    def inner(...)
      @t.add(...)
    end
    @t.__send__(...)
  end
  def send_ary(args)
    @t.public_send(*args)
  end
end

class CounterName
  attr_reader :calls
  def initialize(str)
    @str = str
    @calls = 0
  end
  def to_str
    @calls += 1
    @str
  end
end

class FlipToStr
  attr_reader :calls
  def initialize(first, second)
    @first = first
    @second = second
    @calls = 0
  end
  def to_s = "harmless"
  def to_str
    @calls += 1
    @calls == 1 ? @first : @second
  end
end

def call_poly(o, m, *a) = o.public_send(m, *a)
def call_inclu(o, suf, &b) = o.public_send("inclu#{suf}", &b)
def sneak(o, m, a) = o.send((o = Dummy.new; m), a)

module Outer
  VAL = Dummy.new
end
$outer_calls = 0
def get_outer
  $outer_calls += 1
  Outer
end

module SimpleMod
  extend SimpleConcern
  included { def hi = :first }
end
class SimpleHost
  include SimpleMod
end

module M1
  extend DepConcern
  included { def m1 = 1 }
end
class C1
  include M1
end

def helper_a(o, m, *a) = o.public_send(m, *a)
def helper_b(o, m, *a) = o.public_send(m, *a)

module M2
  extend DepConcern
  included { def m2 = 2 }
end
class C2
  include M2
end

p SimpleHost.new.hi, C1.new.m1 + C2.new.m2
p call_poly(Dummy.new, :"pi#{'ng'}", 4)
p call_inclu(Dummy.new, "ded") { :ok }
p helper_a(Dummy.new, :ping, 10), helper_b(Dummy.new, :ping, 20)
p sneak(Dummy.new, :extended, 1)

nm = :ping
p get_outer::VAL.send(nm), $outer_calls

w = ForwardWrap.new(Calc.new)
p w.outer(:add, 2, 3), w.inner(4, 5)

p call_poly(SimpleMod, :"na#{'me'}")
p helper_a(DepConcern, :name), helper_b(DepConcern, :name)
p sneak(DepConcern, :is_a?, Module)

c1 = CounterName.new("name")
p [:counter_send, call_poly(SimpleMod, c1), c1.calls]
c2 = CounterName.new("name")
p [:counter_fwd, ForwardWrap.new(SimpleMod).outer(c2), c2.calls]
c3 = CounterName.new("name")
c3_args = [c3]
p [:counter_splat, ForwardWrap.new(SimpleMod).send_ary(c3_args), c3.calls, c3_args[0].equal?(c3)]
c4 = CounterName.new("name")
p [:counter_frozen_splat, ForwardWrap.new(SimpleMod).send_ary([c4].freeze), c4.calls]
f1 = FlipToStr.new("name", "included")
p [:flip_send, call_poly(SimpleMod, f1), f1.calls]
f2 = FlipToStr.new("name", "included")
f2_args = [f2]
p [:flip_splat, ForwardWrap.new(SimpleMod).send_ary(f2_args), f2.calls, f2_args[0].equal?(f2)]
