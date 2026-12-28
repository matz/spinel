# A def of a builtin's name below a class over Array, Hash or String, run after
# calls of it: the calls in the methods of the class above are the builtin's
# until then, and the object's class picks from then on.
class Stack < Array
  def top = last
  def both = [first, self.first(2), map { |x| x + 1 }, include?(2)]
  def walk
    out = []
    each { |x| out << x }
    out
  end
  def add(x) = push(x)
end
class Odd < Stack; end
def run(o)
  p o.top, o.both, o.walk, o.length, o.sum, o.map { |x| x * 2 }
  o.add(9)
  p o.length, o.to_a
  p o[0], o.join("-"), o.empty?
end
run(Stack.new([1, 2])); run(Odd.new([1, 2]))
class Odd
  def last = :last
  def first(n = 0) = [:first, n]
  def map = [yield(10), yield(20)]
  def include?(x) = "no"
  def each
    yield 7
    self
  end
  def push(*x) = super(*x, :more)
  def length = 100
  def sum = :sum
  def [](i) = "at#{i}"
  def join(s) = s * 3
  def empty? = nil
end
run(Stack.new([1, 2])); run(Odd.new([1, 2]))

class Text < String
  def loud = upcase + "!"
  def lines_of = each_char.to_a
  def has = [start_with?("a"), sub("a", "b"), length, self + "z"]
end
class Mute < Text; end
def say(t) = p(t.loud, t.lines_of, t.has, t.reverse, t.gsub("b") { |m| m * 2 })
say(Text.new("abc")); say(Mute.new("abc"))
class Mute
  def upcase = "mute"
  def start_with?(*) = 3
  def sub(a, b) = a + b
  def length = -1
  def +(o) = "plus"
  def reverse = :rev
  def gsub(x) = yield("q")
end
say(Text.new("abc")); say(Mute.new("abc"))

class Table < Hash
  def ask(k) = [self[k], fetch(k, 0), key?(k), keys, size]
  def pairs = map { |k, v| [k, v] }
end
class Shy < Table; end
def look(h)
  h[:a] = 1
  p h.ask(:a), h.ask(:b), h.pairs, h.values
end
look(Table.new); look(Shy.new)
class Shy
  def [](k) = "get"
  def []=(k, v)
    super(k, v + 1)
  end
  def fetch(k, d) = [:f, d]
  def key?(k) = :maybe
  def keys = []
  def size = :big
  def values = 5
end
look(Table.new); look(Shy.new)
if ARGV.empty?
  class Shy
    def merge(o) = "merged"
  end
end
p Shy.new.merge({ b: 1 }), Table.new.merge({ b: 1 })
class Never < Array; end
class Never
  def first = 1
end if ARGV.size > 5
p Never.new([4]).first
