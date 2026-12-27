# puts of an object that answers to_ary beside a splat prints the Array's elements.
class O; def to_ary = ["line"]; def to_s = "wrong"; end
rest = [1]
o = O.new
puts o, *rest
puts *rest, o
puts o, *[]
class Bad; def to_ary = 3; def to_s = "bad"; end
begin; puts Bad.new, *rest; rescue TypeError => e; puts e.message; end
class Nn; def to_ary = nil; def to_s = "nn"; end
puts Nn.new, *rest
puts o
class St < Struct.new(:a); end
class Lst; def initialize(n) = @n = n; def to_ary = @n.zero? ? [] : [Lst.new(@n - 1), "l#{@n}"]; end
class E; include Enumerable; def each = yield(1); end
class Er; def to_ary = raise("boom"); end
r = [nil, :s, 1.5, 2**70, String, true]
puts 1, *r
puts St.new(1).a, *r
puts Lst.new(3), *r
puts *r, Lst.new(2), *r
puts Lst.new(0), *[]
puts Lst.new(1), [Lst.new(2), [Lst.new(1)]], *r
begin; puts Er.new, *r; rescue => e; puts e.message; end
def f = 3
puts Lst.new(2), f
a = [1, Lst.new(1)]
a << a
puts 0, *a
