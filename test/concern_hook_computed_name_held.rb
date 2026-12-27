# A computed call beside an expanded hook resolves as it does without one: a
# receiver held in a local, a constant receiver with a name a def computes,
# and a name from a `to_str` object.
module Hook
  def append_features(base)
    super
    base.class_eval(&@blk) if instance_variable_defined?(:@blk)
  end

  def included(base = nil, &block) = base.nil? ? @blk = block : super
end

module Greeter
  extend Hook
  included { def hi = :hi }
end

class Person
  include Greeter
end
p Person.new.hi

class Target
  def self.ping(*args) = [:ping, args]
end

held = Target
p held.send(%w[ping z][ARGV.size])

def concat_name = Target.send("pi" + "ng")

def symbol_name
  name = [:ping, :z].first
  Target.public_send(name, 1)
end

def local_receiver
  held = Target
  x = +"a"
  name = "pi" + "ng"
  [1].each { x << "b" }
  p held.__send__(name, x)
end

class Name
  def to_str = "ping"
end

def object_name = Target.send(Name.new)

p concat_name, symbol_name, object_name
local_receiver
