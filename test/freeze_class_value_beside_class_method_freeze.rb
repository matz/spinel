# A boxed `freeze` on a value that can be a Class, in a program where one
# class defines `self.freeze` and plain classes define `freeze`: a class
# with no `self.freeze` of its own answers the builtin Class#freeze, the
# class itself.
class Registry
  def self.freeze
    puts "Registry.freeze"
    [self]
  end
end

class Chain
  include Enumerable

  def each = nil

  def freeze
    puts "Chain#freeze"
    super
  end
end

class Callback
  def freeze
    puts "Callback#freeze"
    super
  end
end

# each plain class's own freeze runs on a boxed receiver
items = [Callback.new, Chain.new]
items.each(&:freeze)
p items.map(&:frozen?)

[Registry, String, [1]].each { |v| p v.freeze.frozen? }
p String.frozen?

# a send by a name known at run time, as in a predicate assertion
def pred(o, op) = o.__send__(op)

p pred(Registry, :frozen?)
p pred([1], :frozen?)
p pred(Integer, :freeze)
p Integer.frozen?
p pred(Callback.new, :freeze).frozen?
