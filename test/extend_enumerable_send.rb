# A class that extends Enumerable answers its methods by name too: send, respond_to?, method.
class Three
  extend Enumerable
  def self.each
    yield 3
    yield 1
    yield 2
    self
  end
  def self.count(*) = :own
end

p Three.send(:map) { |x| x + 1 }
p Three.public_send(:to_a)
p Three.__send__(:zip, [4, 5, 6])
p Three.__send__("min_by", 2) { |x| -x }
p Three.send(:inject, 10) { |a, b| a + b }
p Three.respond_to?(:sort_by), Three.respond_to?(:shuffle)
p Three.method(:map).call { |x| x * 2 }
p Three.method(:reduce).call(:+)

# the class's own method comes first
p Three.send(:count, 1)

# a name known only at run time
%i[sort max sum].each { |m| p Three.send(m) }

# the class as a value, the arguments and the block handed on
def pass(t, *a, &b) = t.__send__(:first, *a, &b)
[Three, [7, 8, 9]].each { |t| p pass(t), pass(t, 2) }

module Four
  class << self
    include Enumerable
    def each = yield(4)
  end
end
p Four.send(:include?, 4)

class Sub < Three; end
p Sub.send(:to_a)

# a subclass walks its own each
class Wider < Three
  def self.each
    yield 8
    super
  end
  def self.max(*) = :mine
end
class Widest < Wider; end
%i[sort max count to_a].each { |m| p [Three, Wider, Widest].map { |k| k.send(m) } }
p Wider.respond_to?(:sort), Widest.send(:map) { |x| x + 1 }
