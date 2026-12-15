module Enumerable
  def index_with(default = nil)
    h = {}
    each { |e| h[e] = block_given? ? yield(e) : default }
    h
  end

  def tag(label) = [label, to_a]
end

class Bag
  include Enumerable
  def each
    yield 2
    yield 3
  end
end

p Bag.new.index_with(9)
p Bag.new.tag("t")
