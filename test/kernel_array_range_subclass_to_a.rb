# Array() asks a Range subclass for its own to_a.
class R < Range
  def to_ary = nil
  def to_a = [:x]
end
class Q < Range
  def to_a = [:y]
end
class B < Range
  def to_a = 7
end
class P < Range; end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
[R.new(1, 3), Q.new(1, 3), B.new(1, 3), P.new(1, 3), 1..2, "a".."c", Q.new("a", "b"), { a: 1 }].each { |r| e { Array(r) } }
e { Array(R.new(1, 3)) }
e { Array(Q.new(1, 3)) }
e { Array(B.new(1, 3)) }
