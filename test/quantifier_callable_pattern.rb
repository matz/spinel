# any?, all?, none? and one? with a Proc, a Method or a curried Proc for the
# pattern call it with each element (Proc#===), as grep and `when` do, also
# where the pattern is known only at run time.
class A; def ok?(n) = n > 0; end
pr = ->(a) { a.ok?(1) }
p [A.new].any?(pr)
p [A.new].all?(pr)
p [A.new].none?(pr)
p [A.new].one?(pr)
p [A.new].grep(pr).size, [A.new].grep_v(pr).size
case A.new
when pr then puts "hit"
else puts "miss"
end

gt1 = ->(a) { a > 1 }
p [1, 2].any?(gt1)
p [1, 2].all?(gt1)
p [1, 2].none?(gt1)
p [1, 2].one?(gt1)
p [1, 2].grep(gt1), [1, 2].grep_v(gt1)
case 2
when gt1 then puts "hit"
else puts "miss"
end

big = ->(a) { a > 1 }
calls = 0
counted = ->(a) { calls += 1; a == 2 }
p [1, 2, 3].any?(counted), calls
calls = 0
p [1, 2, 3].all?(counted), calls
calls = 0
p [1, 2, 3].none?(counted), calls
calls = 0
p [2, 2, 3].one?(counted), calls
p [].any?(big), [].all?(big), [].none?(big), [].one?(big)
pr = proc { |a| a.to_s == "b" }
p %w[a b].any?(pr), %w[a b].all?(pr), %w[a b].none?(pr), %w[a b].one?(pr)
p [1.5, 0.5].any?(big), [1.5, 0.5].all?(big)
p [1, "x", nil, :s].any?(->(v) { v.nil? }), [1, "x", nil].all?(->(v) { v })
p (1..4).any?(big), (1..4).all?(big), (1..4).none?(big), (1..4).one?(->(v) { v == 4 })
h = { a: 1, b: 2 }
p h.any?(->(kv) { kv[1] == 2 }), h.all?(->(kv) { kv[0].is_a?(Symbol) }), h.none?(->(kv) { kv[1] > 5 }), h.one?(->(kv) { kv[1] == 1 })
def is_odd(n) = n.odd?
m = method(:is_odd)
p [1, 2].any?(m), [1, 3].all?(m), [2, 4].none?(m), [1, 2].one?(m)
p [1, 2].grep(m), [1, 2].grep_v(m)
case 3
when m then puts "odd"
else puts "even"
end
require "set"
p Set[1, 2].any?(big), Set[1, 2].all?(big)
class Bag
  include Enumerable
  def initialize(*x) = @x = x
  def each(&b) = @x.each(&b)
end
p Bag.new(1, 2).any?(big), Bag.new(1, 2).all?(big), Bag.new(1, 2).none?(big), Bag.new(1, 2).one?(big)
e = [1, 2, 3].each
p e.any?(big), e.all?(big), e.none?(big), e.one?(big)
p [[1, 2], [3, 4]].any?(->(a) { a.sum > 5 }), [[1, 2]].all?(->(a) { a.size == 2 })
S = Struct.new(:a, :b)
p S.new(1, 2).any?(big), S.new(1, 2).all?(big)
def chk(list, pat) = list.any?(pat)
p chk([1, 2], big), chk([1, 2], 2), chk(["a"], /a/), chk([1], Integer)
pats = [big, 2, Integer]
p pats.map { |q| [1, 2].any?(q) }
p [1, 2].any?(&big)
sym = :odd?.to_proc
p [1, 2].any?(sym), [1, 3].all?(sym)
cur = ->(a, b) { a + b > 2 }.curry[1]
p [1, 2].any?(cur)
p [1, 2].any?(big) ? "y" : "n"
p [3, 4].all?(big) && [0].none?(big)

# a pattern known only at run time
def chk_any(list, pat) = list.any?(pat)
p chk_any([1, 2], ->(a) { a > 1 }), chk_any([1, 2], 5), chk_any(["ab"], ->(s) { s.size == 2 })
def allp(list, pat) = list.all?(pat)
def nonep(list, pat) = list.none?(pat)
def onep(list, pat) = list.one?(pat)
gt2 = ->(a) { a > 1 }
p allp([2, 3], gt2), allp([2, 3], Integer), nonep([0], gt2), nonep([0], 0), onep([1, 2], gt2), onep([1, 2], 1..2)
def sel(list, pat) = list.grep(pat)
p sel([1, 2, 3], gt2), sel([1, 2, 3], 2..3)
def kind(v, pats)
  case v
  when *pats then "hit"
  else "miss"
  end
end
p kind(3, [gt2, "x"]), kind(0, [gt2, "x"]), kind("x", [->(s) { s.is_a?(Integer) }, "x"])
def eq3(pat, v) = pat === v
p eq3(gt2, 5), eq3(gt2, 0), eq3(5, 5), eq3(method(:kind).to_proc.curry, 1).class
mixed = [1, "a", nil, 2.5]
num = ->(v) { v.is_a?(Numeric) }
p mixed.any?(num), mixed.all?(num), mixed.none?(num), mixed.one?(num), mixed.grep(num)
recv = [[1, 2], { a: 1 }, 1..3][0]
p recv.any?(gt2), recv.all?(gt2)
{ a: [1, 2], b: [0] }.each { |k, v| p [k, v.any?(gt2), v.all?(gt2), v.none?(gt2), v.one?(gt2)] }
def meth_pat(n) = n > 1
mp = method(:meth_pat)
p chk_any([1, 2], mp), allp([1, 2], mp), sel([1, 2], mp)
p [1, 2, 3].count(&gt2), [1, 2, 3].find_index(&gt2)
p [3, 4].any?(gt2) ? 1 : 2
