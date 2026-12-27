# frozen_string_literal: true
# Regression test for obj.class.cmeth evaluation order, moving-GC safety,
# and class-method bare dispatch arms (emit_call_class_method_arms).

class Base
  attr_reader :child

  def initialize(child = nil)
    @child = child
  end

  def self.tag(v)
    "#{name}:#{v}"
  end

  def self.multi(v, &blk)
    "B:#{name}:#{v}:#{blk ? blk.call : 0}"
  end

  def self.plain(v)
    "P:#{v}"
  end

  def self.make_one
    new
  end

  def self.make_nested
    new(new)
  end

  def self_dispatch(v)
    "#{self.class.tag(v)}|#{self.class.multi(v) { 3 }}"
  end
end

class Sub < Base
  def self.multi(v, &blk)
    "S:#{name}:#{v}:#{blk ? blk.call : 0}"
  end
end

class BaseErr < StandardError
  def self.kind_tag
    "BaseErr"
  end
end

class SubErr < BaseErr
  def self.kind_tag
    "SubErr"
  end
end

class Holder
  def initialize
    @x = Sub.new
  end

  def swap
    @x = Base.new
    99
  end

  def run
    # Hoisted argument mutates @x; @x.class must capture Sub before swap runs.
    puts @x.class.tag([swap].first)
    @x = Sub.new
    puts @x.class.multi([swap].first) { 7 }
  end
end

class Leaf
  class << self
    attr_accessor :cfg
  end
end

$order = []
def step(n)
  $order << n
  n
end

def make_leaf(n)
  step(n)
  Leaf.new
end

def make_obj(flag)
  flag ? Sub.new : Base.new
end

def churn
  GC.start
  a = []
  200.times { a << Base.new }
  a.size
end

Holder.new.run

x = Sub.new
puts x.class.tag([x = Base.new, 42].last)
x = Sub.new
puts x.class.multi([x = Base.new, 55].last) { 8 }

puts make_obj(true).class.tag([churn].first)
puts make_obj(true).class.multi([churn].first) { 30 }
puts make_obj(false).class.multi([churn].first) { 40 }
puts make_obj(true).class.plain(step(10))

make_leaf(1).class.cfg = [step(2)].first
puts "leaf=#{Leaf.cfg} order=#{$order.inspect}"

# Sequenced String#+ RHS must not hoist obj.class or sg_accessor ahead of LHS.
x = Base.new
s = "hi:"
puts((x = Sub.new; s) + x.class.tag(1))

$order = []
puts((step(1); "x:") + (make_leaf(2).class.cfg = [step(3)].first).to_s)
puts "seq_order=#{$order.inspect}"

# self.class dispatch, exception subclass dispatch, dynamic Class.new(Base), nested bare new.
puts Base.new.self_dispatch(5)
puts Sub.new.self_dispatch(6)
err = (1 == 1) ? SubErr.new("e") : BaseErr.new("e")
puts err.class.kind_tag
dyn = Class.new(Base)
puts dyn.new.class.multi(9) { 11 }
puts Sub.make_nested.child.class.name

puts Base.make_one.class.name
puts Sub.make_one.class.name
puts Base.name
puts Sub.name
