# Array#intersect? converts its operand by to_ary, and raises TypeError for one that is no Array.
class T
  def to_ary = [3, 4]
end
class N
  def to_ary = nil
end
class B
  def to_ary = 5
end
class P; end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
[T.new, N.new, B.new, P.new, nil, 1, "s", [3], {3 => 1}].each do |o|
  e { [0, 3].intersect?(o) }
  e { ["a", 3].intersect?(o) }
  e { [1.5].intersect?(o) }
  e { [:s].intersect?(o) }
  e { [0, 3].intersection(o) }
  e { [0, 3].difference(o) }
end
