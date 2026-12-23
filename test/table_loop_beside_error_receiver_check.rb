# A loop over a constant's table declares its accessors though the program asks
# const_get for a name it computes and reads a NameError's receiver: the read
# only asks whether the receiver is an object it holds, and the one send whose
# name the program computes takes it from Symbol literals.
module Declares
  def field(name) = attr_accessor(name)
end

class Point
  def self.build(x) = [:point, x]
end

def size_of(recv)
  recv.size
rescue NoMethodError => e
  raise unless e.receiver.equal?(recv)
  nil
end

def differs?(a, b, attr)
  !a.__send__(attr).nil? && a.__send__(attr) != b.__send__(attr)
end

def pick(name)
  klass = Object.const_get(name)
  klass.respond_to?(:build) ? klass.build(1) : klass.new
end

class Grown
  extend Declares
  LIST = [:up, :down]
  LIST.each { |name| field(name) }
end

g = Grown.new
g.up = 1
h = Grown.new
h.up = 2
p g.up, g.respond_to?(:down)
p size_of([1, 2]), size_of(Object.new)
[:up, :down].each { |a| p differs?(g, h, a) }
p differs?(g, h, :up)
p pick([:Point, :Grown][ARGV.size])
