# The block of min_by, group_by, inject and their kin runs as each yields,
# where each yields several values at once too: the block takes them as one
# element, and a break, a raise or a return in it stops each where it is.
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

  def lowest = min_by { |a, b| print a; b }
  def grouped = self.group_by { |a, _| a > 2 }
end

class PairHash < Hash
  def each
    print "<1>"
    yield :b, 2
    print "<2>"
    yield :a, 1
    self
  end
end

# one value, none and several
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

class Splat
  include Enumerable
  def initialize(*rows) = @rows = rows
  def each(&block)
    @rows.each { |row| print "<"; block.call(*row) }
    self
  end
end

def show(label)
  puts " #{label}: #{yield.inspect}"
rescue => e
  puts " #{label}: #{e.class}: #{e.message}"
end

def first_over(pairs, n)
  pairs.each_with_object([]) { |(a, b), _| return [a, b] if a > n }
  nil
end

x = Pairs.new
show("min_by") { x.min_by { |a, b| print a, b; a } }
show("max_by") { x.max_by { |a, b| print a, b; a } }
show("minmax_by") { x.minmax_by { |a, b| print a, b; a } }
show("min_by(2)") { x.min_by(2) { |a, b| print a, b; a } }
show("max_by(2)") { x.max_by(2) { |a, b| print a, b; a } }
show("inject") { x.inject { |a, b| print a.inspect, b.inspect; a + b } }
show("reduce") { x.reduce { |a, b| print a.inspect, b.inspect; b } }
show("group_by") { x.group_by { |a, b| print a, b; a.odd? } }
show("partition") { x.partition { |a, b| print a, b; b > 2 } }
show("each_with_object") { x.each_with_object([]) { |(a, b), o| print a, b; o << b } }
show("cycle") { x.cycle(2) { |a, b| print a, b } }
show("drop_while") { x.drop_while { |a, b| print a, b; a == 3 } }
show("one parameter") { x.group_by { |e| print e.inspect; e.size } }

show("min_by break") { x.min_by { |a, b| break a + b } }
show("max_by break") { x.max_by { |a, b| break a + b if a == 1; a } }
show("minmax_by break") { x.minmax_by { break :out } }
show("inject break") { x.inject { |a, b| break [a, b] } }
show("group_by break") { x.group_by { break :out } }
show("partition break") { x.partition { break :out } }
show("min_by raise") { x.min_by { |a, b| raise "at #{a}" } }
show("group_by raise") { x.group_by { |a, b| raise "at #{b}" if a == 1 } }
show("min_by unordered") { x.min_by { |a, b| a == 1 ? "x" : a } }
show("next") { x.partition { |a, b| next true if a == 1; false } }
show("return") { first_over(x, 4) }
show("self") { x.lowest }
show("self.") { x.grouped }

h = PairHash.new
h[:own] = 0
show("hash min_by") { h.min_by { |k, v| print k; v } }
show("hash minmax_by") { h.minmax_by { |k, v| print k; v } }
show("hash inject") { h.inject { |a, b| print a, b; a + b } }
show("hash group_by break") { h.group_by { |k, v| break k } }
show("hash partition") { h.partition { |k, v| print k; v > 1 } }

m = Mixed.new
show("mixed group_by") { m.group_by { |x| print x.inspect; x.class } }
show("mixed partition") { m.partition { |x| print x.inspect; x } }
show("mixed min_by") { m.min_by { |x| print x.inspect; x.to_s } }
show("mixed inject") { m.inject { |a, b| print b.inspect; b } }
show("mixed two") { m.group_by { |a, b| print a.inspect, b.inspect; b } }

s = Splat.new([1, 2], [3], [4, 5, 6])
show("splat max_by") { s.max_by { |a, *b| print a; b.size } }
show("splat partition break") { s.partition { |a, *b| break b if b.empty?; a } }

class Empty
  include Enumerable
  def each
    yield 1, 2 if false
  end
end
show("empty") { [Empty.new.min_by { |a, b| a }, Empty.new.inject { |a, b| a }, Empty.new.group_by { |a, b| a }] }

# a method the program adds to Enumerable takes what each yields
module Enumerable
  def firsts
    out = []
    each { |x| out << x }
    out
  end
end
show("own firsts") { Pairs.new.firsts }
