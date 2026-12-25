# An instance of a subclass of a builtin converts through its class's to_ary where Ruby converts an Array operand.
class T < String
  def to_ary = [3, 4]
end
class N < String
  def to_ary = nil
end
class P < String
end
class Own < String
  def initialize = super("x")
  private def to_ary = [2000, 1]
end
class Sub < T
end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
[T.new, Sub.new, Own.new, N.new, P.new, "s"].each do |t|
  e { [0, 3] + t }
  e { [0, 3] - t }
  e { [0, 3] | t }
  e { [0, 3] & t }
  e { [0, 3].concat(t) }
  e { [0, 3].product(t) }
  e { [[1, t]].flatten.size }
  e { [[5, 6], t].transpose }
  e { [[5, 6], t].to_h }
  e { [1].flat_map { t }.size }
  e { Array.try_convert(t) }
  e { Array(t).size }
end
