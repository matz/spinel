# A super reaching a yielding method answers the block its own method was
# called with, whatever block another call gives that method.
class Parent
  def run = yield(4)
  def guarded = block_given? ? yield(4) : "none"
  def early(stop = false)
    return :stopped if stop
    yield(4)
  end
  def named(&blk) = blk.call(4)
end
class Child < Parent
  def run = super
  def guarded = super
  def early(stop = false) = super
  def named(&blk) = super(&blk)
end
class GrandChild < Child
  def run(&blk) = super(&blk)
end
p Parent.new.run { |x| x.to_s }
p Child.new.run { |x| x + 1 }
p Child.new.run { |x| [x] }
p GrandChild.new.run { |x| x * 1.5 }
p Parent.new.guarded { |x| x.to_s }
p Child.new.guarded { |x| x + 2 }
p Child.new.guarded
p Parent.new.early { |x| x.to_s }
p Child.new.early { |x| x + 3 }
p Child.new.early(true) { |x| x + 3 }
p Parent.new.named { |x| x.to_s }
p Child.new.named { |x| x + 4 }

# the method's other name, beside a prepended module's super
module Wrap
  def try(&blk) = super
end
class Wrapped
  def try = yield(4)
  alias attempt try
  prepend Wrap
end
p Wrapped.new.try { |x| x + 5 }
p Wrapped.new.attempt { |x| x.to_s }

# the value used, not only printed
n = Child.new.run { |x| x + 10 }
puts n + 1
s = Parent.new.run { |x| "<#{x}>" }
puts s + "!"

# a chain of supers, each method called with blocks of several types
class Top
  def run = yield(4)
end
class Second < Top
  def run = super
end
class Third < Second
  def run = super
end
p Top.new.run { |x| x.to_s }
p Second.new.run { |x| x + 1 }
p Third.new.run { |x| [x] }
p Third.new.run { |x| x == 4 }
p Third.new.run { |x| x * 1.5 }

# blocks that reach the method through methods forwarding them, and procs
class Source
  def run = yield(4)
  def call_on = yield(5)
end
class Relay < Source
  def run = super
end
def first_relay(&blk) = Relay.new.run(&blk)
def second_relay(&blk) = Relay.new.run(&blk)
p first_relay { |x| "s#{x}" }
p second_relay { |x| x + 1 }
def first_call(&blk) = Source.new.call_on(&blk)
def second_call(&blk) = Source.new.call_on(&blk)
def outer_first(&blk) = first_call(&blk)
def outer_second(&blk) = second_call(&blk)
p outer_first { |x| "s#{x}" }
p outer_second { |x| x + 1 }
p first_call { |x| [x] }
