# The builtin operator an alias captured, called on a boxed Time or Range
# from inside the reopened operator: the reopened operator runs once.
class Time
  alias sub_without -
  def -(o)
    puts "minus #{o.class}"
    sub_without(o)
  end
end
class Range
  alias eq_without ==
  def ==(o)
    return :sym if o.is_a?(Symbol)
    eq_without(o)
  end
end
xs = [Time.at(100), 1]
ys = ["s", 2.0]
begin
  p xs[0] - ys[0]
rescue TypeError
  puts "TypeError"
end
p((xs[0] - ys[1]).to_i)
rs = [1.0..2.0, "a".."b", 1..2, 0]
p rs[2] == :k
p rs[2] == (1..2)
p rs[2] == (1..3)
p rs[2] != (1..3)
p rs[0] == (1.0..2.0)
p rs[1] == 5
p rs[1] == ("a".."b")
p (1..2) == (1..2)
p (1..2) == :k
