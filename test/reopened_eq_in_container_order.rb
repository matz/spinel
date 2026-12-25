# spinel: gc-stress
# A search or a compare of members that runs ahead of the reopening of == uses the builtin one, and the program's from then on.
class Point; def ==(o) = false; end
Point.new == 2
Pair = Struct.new(:m)

def ask(a, x)
  p [a.include?(x), a.index(x), a.rindex(x), a.count(x), a.dup.delete(x), a == [x], { k: a[0] } == { k: x },
     { k: a[0] }.value?(x), Pair.new(a[0]) == Pair.new(x), [[a[0], 0]].assoc(x)]
end

def all
  ask([1, 2], "1")
  ask([1, "a", nil], "1")
  ask([1.5, 2.5], "1.5")
  ask([:a, :b], "a")
  ask([1, 2], 2)
  ask([1, 2], :a)
  p [[2.0, 1]].assoc(true), [[:q, 1]].assoc(true)
end

all
class Symbol; def ==(o) = o.to_s.eql?(to_s); end
all
class Integer; def ==(o) = o.to_s.eql?(to_s); end
all
class Float; def ==(o) = o.to_s.eql?(to_s); end
all
class Integer; def ==(o) = o.equal?(:a); end
all
