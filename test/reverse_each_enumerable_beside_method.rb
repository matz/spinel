# reverse_each with a block on Enumerable classes among other values, where another class has a method of the name
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    yield 1, 2
    self
  end
end
class Sub < Coll; end
class Lone
  include Enumerable
  def each = yield(5)
  def reverse_each
    yield :mine
    :lone
  end
end
class Named
  def reverse_each
    yield 1
    :named
  end
end
require "set"
Own = Struct.new(:a, :b) { def each = yield(9) }
[Coll.new(1, 2), Sub.new("x"), Lone.new, Named.new, Own.new(1, 2), Set[3, 4], [1, 2], { a: 1 }, 1..3, Coll.new].each do |e|
  o = []
  r = e.reverse_each { |x| o << x }
  p o, r.equal?(e), (r if r.is_a?(Symbol))
  p e.reverse_each { |x| break x }
  p((e.reverse_each { |x| raise "stop" } rescue $!.message))
end
