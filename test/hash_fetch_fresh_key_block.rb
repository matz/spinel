# spinel: gc-stress
# Hash#fetch, #fetch_values and #delete with a key made in the call and a block
# made beside it (`&method(:m)`, `&lambda { }`, a curry): the key belongs to
# nothing but the call, and making the block's proc could free it before the
# block got it.
class A
  def q(*all) = [:q, all, 4.to_s]
end
def one(k) = [:one, k]
def rest(*all) = [:rest, *all]
def s(x) = "s" + x.to_s
q = A.new.method(:q)
a = A.new
ints = {"s1" => 1}
strs = {"s1" => "b"}
boxed = {"s1" => [1], "k" => 2}
mixed = {"s1" => 1, 2 => 3, [1] => "x"}
floats = {"s1" => 1.5}
p ints.fetch(s(1), &method(:one))
p ints.fetch(s(9), &method(:one))
p ints.fetch("k#{s(7)}", &method(:rest))
p ints.fetch(s(9), &lambda { |k| [k, 1.to_s] })
n = 5
p ints.fetch(s(9), &lambda { |k| [k, n] })
p ints.fetch(s(9)) { |k| [k, n] }
p ints.fetch(s(9), &a.method(:q))
p strs.fetch(s(9), &a.method(:q))
p boxed.fetch(s(9), &a.method(:q))
p mixed.fetch(s(9), &a.method(:q))
p mixed.fetch([s(9), s(8)], &a.method(:q))
p mixed.fetch({a: s(9)}, &a.method(:q))
p floats.fetch(s(9), &a.method(:q))
p floats.fetch(s(9), &q)
p ints.fetch_values(s(9), s(1), &a.method(:q))
p ints.dup.delete(s(9), &a.method(:q))
p mixed.dup.delete([s(9)], &a.method(:q))
p strs.dup.delete(s(9), &a.method(:q))
