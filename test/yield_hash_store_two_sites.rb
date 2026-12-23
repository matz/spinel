def two_small(f) = (f ? (h = {}; h[2] = 1; h) : (g = {}; g[2] = yield(2); g))
p two_small(true) { 0 }, two_small(false) { |e| e.to_s }

module Enumerable
  def two(f) = (f ? (h = {}; each { |e| h[e] = 1 }; h) : (g = {}; each { |e| g[e] = yield(e) }; g))
end

class Bag
  include Enumerable
  def each
    yield 2
    yield 3
  end
end

p Bag.new.two(true) { 0 }, Bag.new.two(false) { |e| e.to_s }
