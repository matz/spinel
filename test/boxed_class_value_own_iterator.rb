# A value that may be a class or module, or an Array, calls the class's own map, select, sum, ... with the block.
module Tags
  def self.map(k = 1) = [yield(k), yield(k + 1)]
  def self.select = yield("s") ? "yes" : "no"
  def self.reject = yield("r") ? "yes" : "no"
  def self.zip(*a) = yield(a)
  def self.sum(init = 0) = init + yield(5)
  def self.sort_by = [yield(6)]
  def self.times = yield(7)
  def self.each_with_object(m) = (yield(9, m); m)
end

def do_map(x) = x.map { |v| v }
def do_select(x) = x.select { |v| v }
def do_reject(x) = x.reject { |v| v }
def do_sum(x) = x.sum(10) { |v| v * 2 }
def do_sort_by(x) = x.sort_by { |v| -v }
def do_times(x) = x.times { |v| v }
def ewo(x) = x.each_with_object([]) { |v, m| m << v }
def do_zip(x)
  out = []
  x.zip([1, 2]) { |v| out << v }
  out
end
p do_map(Tags), do_map([4]), do_map({ a: 1 }), do_map(1..3)
p do_select(Tags), do_select([1, nil]), do_select({ a: 1 })
p do_reject(Tags), do_reject([1, nil]), do_reject({ a: 1 })
p do_sum(Tags), do_sum([1, 2]), do_sort_by(Tags), do_sort_by([1, 3, 2])
p do_times(Tags), do_times(3), ewo(Tags), ewo([1, 2]), ewo({ k: 1 }), do_zip(Tags), do_zip([7, 8])

# an outer variable written in the block, one block in another, and a block that yields
def nested(x)
  n = 0
  r = x.map { |v| n += 1; w = v; y = x.map { |q| q }; [w, y.size] }
  [r, n]
end
p nested(Tags), nested([4])
def all(x)
  x.map { |v| yield v }
end
p all(Tags) { |v| v * 2 }, all([3]) { |v| v * 2 }

# return and break
def first(x)
  x.map { |v| return v }
  :none
end
p first(Tags), first([8]), first([])
def stop(x) = x.map { |v| break [v] }
p stop(Tags), stop([8]), stop([])

# beside an object with its own map, one that is Enumerable, a Struct class, and what has none
class Rows
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = (@a.each(&b); self)
  def self.map = [yield(:class)]
end
class Own
  def map = [yield(:own)]
end
S = Struct.new(:a, :b) { def self.select = yield(:s) }
p do_map(Rows), do_map(Rows.new(1, 2)), do_map(Own.new)
p do_select(S), do_select(S.new(1, nil))
[Own, 5, nil].each do |v|
  do_map(v)
rescue NoMethodError => e
  puts e.message
end

# a block and a splat handed on, to a class that is Enumerable itself among others
class Tally
  extend Enumerable
  def self.each = (yield 3; yield 1; self)
end
def ordered(x, *args, &b) = x.sort_by(*args, &b)
def doubled(x, *args, &b) = x.map(*args, &b)
[Tally, [2, 1], 1..2].each { |x| p ordered(x) { |v| -v }, doubled(x) { |v| v * 2 } }
