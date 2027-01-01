# A class held as a run-time value (a parameter, an instance variable) and
# called with a block by a name the builtins have: its own class method
# answers, however it comes by it, and an Array there keeps the builtin's.
# (matz/spinel#20303)
class Colors
  def self.map = [yield("red"), yield("blue")]
  def self.any? = yield("red") ? :own_yes : :own_no
  def self.each_slice(n) = (yield [n]; yield [n, n]; :sliced)
  def self.inject(init = 1) = yield(init, 5)
  def self.to_h = (yield(7); :own_h)
  def self.sum = yield(6) * 2
  class << self
    alias collect map
    def select = [yield(9)]
  end
end
class Shades < Colors
  def self.map = super.reverse
end
module Walks
  def map(*a, by: 1, &b) = [b.call(by, *a)]
end
class Walked; extend Walks; end
class Listed
  extend Enumerable
  def self.each = (yield 3; yield 4; :walked)
end

def do_map(t) = t.map { |x| [x] }
def map_block(t, &b) = t.map(&b)
def map_args(t, *a, **k) = t.map(*a, **k) { |*x| x }
def map_safe(t) = t&.map { |x| x }
def do_collect(t) = t.collect { |x| x }
p do_map(Colors), do_map(Shades), do_map(Walked), do_map(Listed), do_map([1, 2]), do_map({ a: 1 })
p map_block(Colors) { |x| x.size }, map_block(Listed) { |x| -x }, map_block([[1, 2]]) { |a, b| b }
p map_args(Walked), map_args(Walked, 7, by: 2), map_args([5])
p map_safe(Colors), map_safe([1]), map_safe(nil), do_collect(Shades), do_collect([1])

def any(t) = t.any? { |x| x == "red" }
def slices(t)
  r = []
  [t.each_slice(2) { |a, b| r << [a, b] }, r]
end
def do_inject(t) = t.inject { |a, x| a + x }
def inject_from(t, i) = t.inject(i) { |a, x| a + x }
def do_to_h(t) = t.to_h { |x| [x, 1] }
def do_sum(t) = t.sum { |x| x + 1 }
def do_select(t) = t.select { |x| x > 1 }
p any(Colors), any(["red"]), any(Listed), slices(Colors), slices([1, 2, 3]), slices(Listed)[1]
p do_inject(Colors), do_inject([1, 2]), do_inject(Listed), inject_from(Colors, 10), inject_from([1, 2], 10)
p do_to_h(Colors), do_to_h([1]), do_sum(Colors), do_sum([1, 2]), do_select(Colors), do_select([1, 2]), do_select(Listed)

# the walks that answer their receiver answer the class
def with_index(t) = t.each_with_index { |x, i| $seen << [i, x] }
def do_find(t) = t.find { |x| x > 3 }
$seen = []
p with_index(Listed), $seen, do_find(Listed), do_find([1, 5]), do_find([])

# a value that is a class on every way to the call, and one that turns out an Array late
def only(t) = t.map { |x| x }
def id1(x) = x
def id2(x) = id1(x)
def id3(x) = id2(x)
class Box
  attr_accessor :src
  def initialize(s) = @src = s
  def run = src.map { |x| x }
  def late = @src.select { |x| x > 2 }
end
b = Box.new(Colors)
p only(Colors), b.run, b.late
b.src = id3(id3([3, 4, 2]))
p b.run, b.late

# as many values as the class yields, however the block takes them
class Pairs
  def self.map = [yield(1, :a), yield(2, :b)]
end
def two(t) = t.map { |a, b| [b, a] }
def one(t) = t.map { |a| a }
def rest(t) = t.map { |*a| a }
def numbered(t) = t.map { [_2, _1] }
def it_(t) = t.map { it }
[Pairs, [[3, 4]]].each { |t| p two(t), one(t), rest(t), numbered(t), it_(t), map_block(t) { |a, b| [b, a] } }

# who has no such method, or a private one
class Plain; end
class Hidden
  def self.map = [yield(1)]
  private_class_method :map
  def self.mine = self.map { |x| x }
end
[Plain, Walks, Hidden, String, nil, 3].each do |t|
  do_map(t)
rescue NoMethodError => e
  p [e.message, e.name, e.receiver]
end
p Hidden.mine, Object.private_instance_methods(false).grep(/cls/)
