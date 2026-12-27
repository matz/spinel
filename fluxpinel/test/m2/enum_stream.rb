# Enumerable on an object with its own each: the block runs inside each.
class Bag
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each
    @xs.each do |x|
      puts "  give #{x}"
      yield x
    end
    self
  ensure
    puts "  ensure"
  end
end

class Endless
  include Enumerable
  def each
    i = 0
    loop { yield(i += 1) }
  ensure
    puts "  left"
  end
end

class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
    yield [5, 6]
  end
end

def t(name)
  puts name
  p yield
rescue RuntimeError, ArgumentError, ZeroDivisionError => e
  puts "#{e.class}: #{e.message}"
end

# flat_map, group_by, each_slice and each_cons walk each before their block
class Quiet
  include Enumerable
  def each
    yield 3
    yield 1
    yield 2
  end
end

b = Bag.new(3, 1, 2)
quiet = Quiet.new
t("map") { b.map { |x| puts "block #{x}"; x * 10 } }
t("flat_map") { quiet.flat_map { |x| [x, x] } }
t("filter_map") { b.filter_map { x = _1; x * 2 if x > 1 } }
t("select") { [b.select(&:odd?), b.filter { it > 2 }, b.find_all { _1 < 2 }, b.reject(&:odd?)] }
t("partition") { b.partition(&:even?) }
t("group_by") { quiet.group_by(&:odd?) }
t("uniq") { b.uniq { _1 % 2 } }
t("count") { b.count { _1 > 1 } }
t("find") { [b.find { _1 == 1 }, b.detect { _1 > 9 }, b.find(-> { :none }) { false }, b.find_index { _1 == 1 }, b.find_index(2)] }
t("take_while") { [b.take_while { _1 > 1 }, quiet.drop_while { _1 > 1 }] }
t("any") { [b.any? { _1 == 1 }, b.all? { _1 > 1 }, b.none? { _1 == 3 }, b.one? { _1 > 2 }] }
t("pattern") { [b.any?(1), b.all?(Integer), b.none?(3..), b.one?(..1), b.any?, b.all?] }
t("each_with_index") { b.each_with_index { |x, i| puts "at #{i} #{x}" }.class }
t("each_with_object") { b.each_with_object([]) { |x, a| a << x } }
t("each_entry") { b.each_entry { puts "entry #{_1}" }.class }
t("each_slice") { quiet.each_slice(2) { |s| p s }.class }
t("each_cons") { quiet.each_cons(2) { |a, c| p [a, c] }.class }
t("inject") { [b.inject { |a, x| a * 10 + x }, b.reduce(100) { |a, x| a + x }, b.inject(:+), b.inject(5, :+)] }
t("sum") { [b.sum { _1 * 2 }, b.sum(1.5) { _1 }] }
t("max") { [b.max { |a, c| a <=> c }, b.min { |a, c| a <=> c }, b.minmax { |a, c| c <=> a }] }
t("by") { [b.max_by { _1 }, b.min_by { _1 }, b.min_by(2) { _1 }, b.minmax_by { -_1 }, b.sort_by { puts "key #{_1}"; -_1 }] }
t("cycle") { b.cycle(2) { print _1, " " } }

t("break") { b.map { |x| break :out if x == 1; x } }
t("raise") { b.each_entry { raise "no" } }
e = Endless.new
t("any endless") { [e.any? { _1 > 2 }, e.all? { _1 < 2 }, e.none? { _1 > 2 }, e.one? { _1 > 0 }, e.any?(3)] }
t("find endless") { [e.find { _1 > 3 }, e.find_index { _1 > 3 }, e.take_while { _1 < 3 }] }
t("break endless") { e.each_entry { break _1 if _1 > 2 } }
t("map break") { e.map { break _1 * 100 if _1 == 2; _1 } }
t("cycle break") { e.cycle { break _1 if _1 > 2 } }

q = Pairs.new
t("pairs one") { [q.map { |x| x }, q.collect { _1 }] }
t("pairs two") { q.map { |x, y| [y, x] } }
t("pairs splat") { q.map { |*x| x } }
t("pairs select") { [q.select { |x| x }, q.find { |x| x == 1 }, q.find { |x, y| y == 4 }, q.count { |x, y| y }] }
t("pairs index") { q.each_with_index { |(x, y), i| p [x, y, i] }.class }
t("pairs slice") { q.each_slice(2) { |a, c| p [a, c] }.class }
t("pairs inject") { q.inject([]) { |m, (x, y)| m << x << y } }
t("pairs sum") { q.map { |x, y| x + (y || 0) } }

class Grow
  include Enumerable
  attr_reader :a
  def initialize = @a = [1, 2, 3]
  def each
    @a.each { yield _1 }
  end
end
g = Grow.new
t("grows") { g.map { |x| g.a << x * 10 if x < 3; x } }
g = Grow.new
t("shrinks") { g.select { g.a.pop; true } }

c = Bag.new(1, 2, 3)
en = c.map
t("lazy enum") { [en.size, en.next, en.next] }
en.rewind
t("rewind") { en.next }
t("with_index") { c.each_with_index.map { |x, i| x * i } }
t("enum chain") { [c.select.with_index { |_, i| i > 0 }, c.each_slice(2).to_a, c.each_cons(2).map(&:sum), c.sort_by.with_index { |_, i| -i }] }
t("enum endless") { en = e.map; [en.next, en.next, e.select.first(1).size] }
t("bad size") { c.each_slice(0) }

class Own
  include Enumerable
  def initialize(n) = @n = n
  def each
    @n.times { yield _1 }
  end
  def map = :mine
end
t("own") { [Own.new(2).map, Own.new(2).collect { _1 }] }

# what the block of each method gets from a yield of two values
class Two
  include Enumerable
  def each = (yield 1, 2; self)
end
{ map: [], filter_map: [], select: [], reject: [], partition: [], group_by: [], uniq: [], count: [], find: [],
  find_index: [], take_while: [], drop_while: [], any?: [], all?: [], none?: [], one?: [], each_with_index: [],
  each_with_object: [0], each_entry: [], each_slice: [1], each_cons: [1], inject: [0], max_by: [], min_by: [], minmax_by: [],
  sort_by: [], cycle: [1], to_h: [], find_all: [], collect: [], filter: [], detect: [] }.each do |m, args|
  got = []
  Two.new.__send__(m, *args) { |x| got << x; m == :to_h ? [1, 2] : true }
  Two.new.__send__(m, *args) { |*x| got << x; m == :to_h ? [1, 2] : true }
  print m, " ", got.inspect, "\n"
end

# a count of arguments beside the block
p b.max(2) { |x, y| x <=> y }, b.min(2) { |x, y| x <=> y }, b.min_by(2) { _1 }, b.count(1) { true }
