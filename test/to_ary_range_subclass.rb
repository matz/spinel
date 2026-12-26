# A Range subclass is converted by its own to_ary, by Array() too.
class T < Range
  def to_ary = [3, 4]
end
class N < Range
  def to_ary = nil
end
class B < Range
  def to_ary = 7
end
class P < Range; end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message[0, 40]}")
[T.new(1, 2), T.new("a", "b"), N.new(1, 2), B.new(1, 2), P.new(1, 2)].each do |t|
  e { [0, 3] + t }
  e { [0, 3] - t }
  e { [0, 3] & t }
  e { [0, 3].concat(t) }
  e { [0, 3].product(t) }
  e { [[1, t]].flatten.size }
  e { [t].flatten(1).size }
  e { [[5, 6], t].transpose }
  e { [[5, 6], t].to_h }
  e { x, y = t; [x.class, y.class] }
  e { Array.try_convert(t) }
  e { Array(t) }
end
