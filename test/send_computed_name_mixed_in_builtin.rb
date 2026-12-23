# A send whose method name is built at run time, or read out of a container, on
# an object: Enumerable's, Comparable's and a builtin superclass's methods
# answer it as well as the program's own. Each raised NoMethodError.
class Node
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each(&b) = @xs.each(&b)
end

class Sub < Node
  def extra = 5
end

class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end

Pair = Struct.new(:a, :b)
class List < Array; end
class Table < Hash; end
class Text < String; end

def t
  p yield
rescue NoMethodError => e
  puts e.message
end

def pick(o, i, *a) = o.send([:find, :grep, :include?][i], *a)

s = "e"
t { pick(Node.new(1, "b"), 1, String) }
t { pick(Node.new(1, "b"), 2, 1) }
t { Node.new(1, "b").send("gr#{s}p", String) }
t { Node.new(3, 1).send("min" + "") }
t { Node.new(3, 1).public_send("map" + "") { |x| x + 1 } }
t { Sub.new(4, 2).send("#{s}xtra") }
t { Sub.new(4, 2).send("r#{s}duce", :+) }
t { Sub.new(4, 2).send("inject" + "", 1) { |a, b| a + b } }
args = [1]
t { Sub.new(4, 2).send("first" + "", *args) }
t { Ver.new(1).send("b#{s}tween?", Ver.new(0), Ver.new(2)) }
t { Ver.new(1).send("clamp" + "", Ver.new(2), Ver.new(3)).n }
t { Ver.new(1).send([:>, :<][1], Ver.new(2)) }
t { Pair.new(3, 1).send("sort" + "") }
t { List.new([3, 1]).send("siz#{s}") }
t { Table.new.send("siz#{s}") }
t { Text.new("ab").send("upcas#{s}") }

# a name none of them answers
t { Node.new(1).send("zz#{s}") }
t { Ver.new(1).send("gr#{s}p", 1) }

# in a proc inside a method, where the call's error arm names self
class Outer
  def run(o, i, *a) = proc { |_| proc { o.send([:find, :grep][i], *a) }.call }.call(1)
end
t { Outer.new.run(Node.new(1, "b"), 1, String) }

# another class's method of the name takes another count
class Other
  def length(x) = x
  def sort(a, b, c) = a
  def sub(a, b) = a
end
t { List.new([3, 1]).send("leng" + "th") }
t { Node.new(3, 1).send([:sort][0]) }
t { Other.new.send("leng" + "th", 3) }
t { Text.new("a").send("s" + "ub", "a") { "b" } }
t { Text.new("a").send("s" + "ub", "a", "c") }
