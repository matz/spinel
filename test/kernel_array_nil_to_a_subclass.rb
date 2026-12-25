# Array() of a builtin subclass whose own to_a answers nil is [x], and raises for an answer that is no Array.
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
class Q < Range
  def to_a = nil
end
class T < Time
  def to_ary = nil
  def to_a = nil
end
class T2 < Time
  def to_a = nil
end
class T3 < Time
  def to_a = 5
end
class T4 < Time
  def to_ary = nil
  def to_a = 5
end
class H < Hash
  def to_a = nil
end
class S < String
  def to_a = nil
end
e { Array(Q.new(1, 3)).size }
e { Array(T.at(0)).size }
e { Array(T2.at(0)).size }
e { Array(T3.at(0)).size }
e { Array(T4.at(0)).size }
e { Array(H.new).size }
e { Array(S.new("a")).size }
[Q.new(1, 3), T.at(0), T2.at(0), T3.at(0), T4.at(0), H.new, S.new("a"), Time.at(0), 1..2].each { |x| e { Array(x).size } }
