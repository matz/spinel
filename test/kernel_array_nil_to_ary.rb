# Array() turns to to_a, or to the builtin's items, after a nil to_ary of a builtin subclass.
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
class R < Range
  def to_ary = nil
  def to_a = [:x]
end
class N < Range
  def to_ary = nil
end
class H < Hash
  def to_ary = nil
  def to_a = [:h]
end
class HN < Hash
  def to_ary = nil
end
class S < String
  def to_ary = nil
  def to_a = [:s]
end
class SN < String
  def to_ary = nil
end
class T < Time
  def to_ary = nil
end
class M < Range
  def to_ary = self.begin > 1 ? [:m] : nil
end
class B < Range
  def to_ary = 5
end
class Y < Range
  def to_ary = [:y]
end
e { Array(R.new(1, 3)) }
e { Array(N.new(1, 3)) }
e { Array(H.new) }
e { h = HN.new; h[1] = 2; Array(h) }
e { Array(S.new("a")) }
e { Array(SN.new("a")) }
e { Array(T.at(0)).size }
e { Array(M.new(2, 3)) }
e { Array(B.new(1, 3)) }
e { Array(Y.new(1, 3)) }
