# `...` handed to a receiver that is an Array or an object whose method of the name is an alias: the forwarder
# passes each what its call had, as beside a method written with the name.
class Shelf
  def initialize = @h = { a: 1 }
  def read(k, default: nil, &b) = @h[k] || (b ? b.call(k) : default)
  alias fetch read
end
class Logged
  attr_reader :log
  def initialize(t)
    @t = t
    @log = []
  end
  def fetch(...)
    @log << :fetch
    @t.fetch(...)
  end
  alias get fetch
end
a = Logged.new(Shelf.new)
p a.fetch(:a), a.fetch(:b, default: 5), a.fetch(:c) { |k| k.to_s }, a.get(:a)
b = Logged.new([1, 2, 3])
p b.fetch(0), b.fetch(9, :none), b.fetch(9) { |i| i * 2 }, b.get(1)
p a.log.size, b.log.size
# one alias_method makes, of a method with a keyword
class Bag
  def has(x, y: 1) = [x, y]
  alias_method :index, :has
end
class W
  def initialize(t) = @t = t
  def index(...) = @t.index(...)
end
p W.new([1, 2]).index(2), W.new(Bag.new).index(3, y: 4), W.new([5, 6]).index { |x| x == 6 }
# a forwarder no call names
class Shop
  def include?(x) = x == 3
  alias member? include?
end
class Front
  def initialize(t) = @t = t
  def include?(...) = @t.include?(...)
  def member?(...) = @t.member?(...)
end
p Front.new([1, 2]).include?(2), Front.new(Shop.new).include?(3)
