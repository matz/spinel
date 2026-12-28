# A class over Array, Hash or String whose def of a builtin's name runs after a
# call of it: until then the call is the builtin's, its block and its arguments
# with it.
class Stack < Array; end
class Odd < Stack; end
def run(o)
  p o.last, o.first(2), o.sum, o.map { |x| x * 2 }, o.include?(1), o.reverse
  p o.min, o.count, o.each_slice(1).to_a, o.find { |x| x > 1 }, o.length, o[0]
end
run(Odd.new([1, 2])); run(Stack.new([1, 2]))
class Odd
  def last = :last
  def first(n = 0) = [:first, n]
  def sum = :sum
  def map = [yield(10), yield(20)]
  def include?(x) = "no"
  def reverse = super + [0]
  def min = nil
  def count = 1.5
  def each_slice(n) = [n, :slice]
  def find = yield(10)
  def length = 100
  def [](i) = "at#{i}"
end
run(Odd.new([1, 2])); run(Stack.new([1, 2]))

class One < Array; end
def one(o) = p(o.map { |x| x }, o.select { |x| x })
one(One.new([1, 2]))
class One
  def map = yield(10)
  def select = yield(3)
end
one(One.new([1, 2]))

class Mute < String; end
def say(t) = p(t.upcase, t.start_with?("a"), t.sub("a", "b"), t.size, t.gsub("b") { |m| m * 2 }, t + "z")
say(Mute.new("abc"))
class Mute
  def upcase = "mute"
  def start_with?(*) = 3
  def sub(a, b) = a + b
  def size = -1
  def gsub(x) = yield("q")
  def +(o) = "plus"
end
say(Mute.new("abc"))

class Shy < Hash; end
def look(h)
  h[:a] = 1
  p h[:a], h.fetch(:b, 0), h.key?(:a), h.keys, h.size, h.map { |k, v| [k, v] }, h.merge({ b: 1 })
end
look(Shy.new)
class Shy
  def [](k) = "get"
  def []=(k, v)
    super(k, v + 1)
  end
  def fetch(k, d) = [:f, d]
  def key?(k) = :maybe
  def keys = []
  def size = :big
  def merge(o) = "merged"
end
look(Shy.new)

# one that never runs is no method of the class
class Never < Array; end
p Never.new([4]).first
class Never
  def first = 1
end if ARGV.size > 5
p Never.new([4]).first

# with blocks: names Enumerable has, and names Array and Hash have themselves
class Walk < Array; end
class Pairs < Hash; end
def walk(o)
  p o.each_with_index { |x, i| x }, o.group_by { |x| x > 1 }, o.sort { |a, b| b <=> a }, o.tally, o.max(1)
  p o.each_with_object([]) { |x, a| a << x }, o.partition { |x| x > 1 }, o.reduce(1) { |a, b| a + b }, o.count { |x| x > 1 }
end
def pairs(h)
  p h.map { |k, v| v }, h.filter_map { |k, v| v }, h.min_by { |k, v| -v }, h.count, h.sum { |k, v| v }, h.tally
end
[Walk.new([1, 2]), [3, 1]].each { |o| walk(o) }
pairs(Pairs[{ a: 1, b: 2 }])
class Walk
  def each_with_index = yield(7, 8)
  def group_by = :group
  def sort = yield(1, 2)
  def tally = {}
  def max(n) = [n]
  def each_with_object(a) = a
  def partition = [yield(0), yield(5)]
  def reduce(x) = yield(x, x)
  def count = nil
end
class Pairs
  def map = :map
  def filter_map = yield(:k, 9)
  def min_by = nil
  def count = "many"
  def sum = yield(:k, 1) + 1
  def tally = super.size
end
[Walk.new([1, 2]), [3, 1]].each { |o| walk(o) }
pairs(Pairs[{ a: 1, b: 2 }])
