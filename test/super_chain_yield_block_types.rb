# Blocks of different types handed down a super chain to a yield that is
# not the method's tail: each call answers its own block's value.

class A
  def m = yield + yield
end
class B < A
  def m = super
end
class C < B
  def m = super
end
class D < C
  def m = super
end
p B.new.m { 1 }
p C.new.m { "s" }
p D.new.m { 2.5 }

# a direct call of the parent beside a child's super
class E
  def twice = yield * 2
end
class F < E
  def twice = super
end
p E.new.twice { 3 }
p F.new.twice { [1] }

# the yield held in a local, and an argument changed on the way down
class G
  def pair(k)
    x = yield(k)
    [x, x]
  end
end
class H < G
  def pair(k) = super
end
class I < H
  def pair(k) = super(k + 1)
end
p H.new.pair(1) { |v| v * 2 }
p I.new.pair(1) { |v| v.to_s * 2 }
p I.new.pair(2) { |v| v / 4.0 }

# the yield behind an ensure
class J
  def show
    r = yield
    r.inspect
  ensure
    nil
  end
end
class K < J
  def show = super
end
class L < K
  def show = super
end
p K.new.show { :a }
p L.new.show { nil }
p L.new.show { [1] }

# a tail yield given a Float block at one call and a nil block at another
class M
  def v = yield
end
class N < M
  def v = super
end
class O < N
  def v = super
end
p N.new.v { 2.5 }
p N.new.v { nil }
p O.new.v { 3 }
p O.new.v { nil }
