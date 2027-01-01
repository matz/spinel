# `self.class[...]` of an Array or Hash subclass runs no initialize: a variable
# that only initialize sets is nil, with and without a subclass.
class Counted < Hash
  attr_reader :count
  def initialize(*)
    super
    @count = 1
  end

  def copy = self.class[to_h]
end

p Counted.new.count, Counted.new.copy.count

class Tallied < Counted
end

p Tallied.new.copy.count, Tallied.new.copy.class

class Stack < Array
  attr_reader :depth
  def initialize(*)
    super
    @depth = 2
  end

  def pair = self.class[first, last]
end

s = Stack.new([4, 5, 6])
p s.depth, s.pair, s.pair.depth
