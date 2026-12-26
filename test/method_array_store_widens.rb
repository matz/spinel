# A Method of a storing builtin taken on an Array of one kind of element
# (map!, fill, concat, unshift, insert, replace) may store another kind: the
# Array holds it, for every name it has.
def try(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue TypeError, FrozenError, NoMethodError => e
  puts "#{n}: #{e.class}"
end
try(1) { a = [1, 2]; a.method(:map!).call { |x| x.to_s }; a }
try(2) { a = [1, 2]; f = a.method(:collect!); f.call { |x| x * 1.5 }; a }
try(3) { a = [1, 2]; f = a.method(:fill); f.call("q"); a }
try(4) { a = [1.5]; f = a.method(:fill); f.call(2); a }
try(5) { a = [1.5]; f = a.method(:unshift); f.call(3); a }
try(6) { a = ["x"]; f = a.method(:prepend); f.call(:y, nil); a }
try(7) { a = [1, 2]; f = a.method(:concat); f.call(["s"], [2.5]); a }
try(8) { a = [1, 2]; f = a.method(:insert); f.call(1, "m"); a }
try(9) { a = [1, 2]; f = a.method(:replace); f.call(["z", 1]); a }
try(10) { a = [1, 2]; b = a; b.method(:concat).call(["s"]); a }
try(12) { a = [1, 2]; f = a.method(:append); f.call("s", 3); a }
try(19) { a = [1.5]; f = a.method(:push); f.call(3); a }
try(20) { a = [1.5, 2.5]; f = a.method(:[]=); f.call(0, 3); a }
# the same kind still goes in
try(13) { a = [1, 2]; a.method(:map!).call { |x| x + 1 }; a.sum }
try(14) { a = ["x"]; a.method(:fill).call("q"); a.join("-") }
try(15) { a = [3, 1]; a.method(:insert).call(1, 2); a.sort }
try(11) { a = [1, 2]; [3, 4].each(&a.method(:<<)); a.sum }
# passed as a block
try(16) { a = [1]; [["s"], [:t]].each(&a.method(:concat)); a }
try(17) { a = [1]; ["s", 2.5].each(&a.method(:unshift)); a }
# an instance variable, a method's value and an argument
class Row
  attr_reader :cells
  def initialize; @cells = [1, 2]; end
  def filler = @cells.method(:fill)
end
r = Row.new
r.filler.call("z")
p r.cells, r.cells.size
def ints = [4, 5]
v = ints
v.method(:map!).call(&:to_s)
p v
def widen(list) = list.method(:map!).call { |x| "<#{x}>" }
w = [6, 7]
widen(w)
p w
# a frozen Array is refused
try(18) { a = [1, 2].freeze; a.method(:map!).call { |x| x.to_s }; a }
# an Array no such Method is taken on is left alone
n = [1, 2, 3]
p n.method(:sum).call, n.map { |x| x * 2 }
# the Array of a method's branches, a parameter, a global, a constant, an
# Array.new and a copy
def pick(f) = f ? [1, 2] : [3]
def put(list, v) = list.method(:fill).call(v)
$g = [1, 2]
K = [1, 2]
try(21) { a = pick(true); a.method(:fill).call("s"); a }
try(22) { a = [1, 2]; put(a, "x"); b = a.dup; put(a, 5); [a, b] }
try(23) { $g.method(:concat).call(["s"]); $g }
try(24) { K.method(:map!).call(&:to_s); K }
try(25) { a = Array.new(2, 0); a.method(:fill).call("s"); a }
try(26) { a = [1, 2]; fs = [a.method(:map!), a.method(:fill)]; fs[1].call("z"); a }
# the Method called where the capture is not in sight
class Held
  attr_accessor :a
  def initialize(a) = @a = a
  def cb = @a.method(:unshift)
end
def run(m, *v) = m.call(*v)
try(27) { q = Held.new([1]); q.cb.call("s"); q.a }
try(28) { a = [1, 2]; run(a.method(:concat), ["s"], [nil]); a }
try(29) { a = %w[x y]; a.method(:replace).to_proc.call([1]); a }
try(30) { a = [1, 2]; e = a.method(:map!).call; e.with_index { |x, i| "#{x}#{i}" }; a }
