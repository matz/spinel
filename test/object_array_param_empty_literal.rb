# A parameter that holds an object Array, given an empty literal at one call and a changed dup of it at another.
class Net
  attr_reader :name

  def initialize(name)
    @name = name
  end
end

class Policy
  def self.default
    new([])
  end

  def initialize(nets)
    @nets = nets
  end

  def deny(a)
    denied = @nets.dup
    denied << a
    Policy.new(denied)
  end

  def names = @nets.map(&:name)
end

first = Policy.default
second = first.deny(Net.new("a"))
third = second.deny(Net.new("c"))
p first.names, second.names, third.names
p Policy.new([]).names, Policy.new([]).deny(Net.new("d")).names, first.names
