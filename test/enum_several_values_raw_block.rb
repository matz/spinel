# filter_map, flat_map, count, any? and their kin hand their block the values
# as each yields them, while each runs: one parameter takes the first, and a
# break or an early answer stops each where it is.
class Pairs
  include Enumerable
  def each
    print "<1>"
    yield 3, 4
    print "<2>"
    yield 1, 2
    print "<3>"
    yield 5, 6
    self
  end

  def seconds = filter_map { |_, b| b }
  def firsts = self.flat_map { |a| [a] }
end

# no value, one and several
class Mixed
  include Enumerable
  def each
    print "<1>"
    yield 3, 4
    print "<2>"
    yield
    print "<3>"
    yield 5
    print "<4>"
    yield [6, 7]
    self
  end
end

class Triples
  include Enumerable
  def initialize(*rows) = @rows = rows
  def each(&block)
    @rows.each { |row| block.call(*row) }
    self
  end
end

class PairHash < Hash
  def each
    yield :a, 1
    yield :b, 2
    self
  end
end

class Listish
  def initialize(list) = @list = list
  def to_ary = @list
end

def show(label)
  puts " #{label}: #{yield.inspect}"
rescue => e
  puts " #{label}: #{e.class}: #{e.message}"
end

def first_even(pairs)
  pairs.count { |a, b| return [a, b] if b.even? }
end

x = Pairs.new
show("filter_map one") { x.filter_map { |a| print a.inspect; a if a > 1 } }
show("filter_map two") { x.filter_map { |a, b| print a, b; b if a > 1 } }
show("flat_map one") { x.flat_map { |a| print a.inspect; [a, 0] } }
show("flat_map two") { x.flat_map { |a, b| print a, b; [b, a] } }
show("flat_map plain") { x.flat_map { |a, b| b } }
show("flat_map to_ary") { x.flat_map { |a, b| Listish.new([a, b]) } }
show("collect_concat") { x.collect_concat { |a| [a] } }
show("count one") { x.count { |a| print a.inspect; a < 5 } }
show("count two") { x.count { |a, b| print b; b > 2 } }
show("any?") { x.any? { |a| print a.inspect; a == 1 } }
show("all?") { x.all? { |a| print a.inspect; a == 3 } }
show("none?") { x.none? { |a, b| print b; b == 2 } }
show("one?") { x.one? { |a| print a.inspect; a.odd? } }
show("splat") { x.filter_map { |*a| a } }
show("head and rest") { x.filter_map { |a, *b| b } }
show("optional") { x.filter_map { |a, b = 9, c = 8| [a, b, c] } }
show("numbered") { x.filter_map { _1 } }
show("numbered two") { x.filter_map { [_2, _1] } }
show("it") { x.filter_map { it } }
show("symbol") { x.filter_map(&:to_s) }
show("break") { x.filter_map { |a| break a } }
show("break late") { x.flat_map { |a, b| break b if a == 1; [a] } }
show("raise") { x.count { |a| raise "at #{a}" } }
show("next") { x.count { |a, b| next true if b == 2; false } }
show("return") { first_even(x) }
show("self") { x.seconds }
show("self.") { x.firsts }
show("nested") { x.filter_map { |a, b| x.any? { |c| c == b - 1 } && b } }
show("splat flat_map") { x.flat_map(*ARGV) { |a| [a] } }

m = Mixed.new
show("mixed filter_map") { m.filter_map { |a| print a.inspect; a } }
show("mixed count") { m.count { |a, b| print a.inspect, b.inspect; b } }
show("mixed flat_map") { m.flat_map { |*a| a } }
show("mixed all?") { m.all? { |a| print a.inspect; a } }

t = Triples.new([1, 2, 3], [4, 5, 6])
show("three") { t.filter_map { |a, b, c| a + b + c } }
show("three one") { t.count { |a| a == 4 } }
show("hash subclass") { PairHash.new.filter_map { |k| k } }
show("hash subclass flat_map") { PairHash.new.flat_map { |k, v| [k] * v } }
show("empty") { [Triples.new.filter_map { |a| a }, Triples.new.count { |a| a }, Triples.new.any? { |a| a }, Triples.new.all? { |a| a }] }
