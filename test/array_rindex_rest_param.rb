pairs = [["a", 1], ["b", 2], ["b", 3]]
p pairs.rindex { |*args| args.size == 1 && args.first[0] == "b" }
p pairs.rindex { |name, n = 0| name == "b" && n == 2 }
p pairs.rindex { |*args| args == [["c", 4]] }

$row = [7, "x"]
class Pair
  def to_ary = $row
end
pair = Pair.new
p [0, pair].rindex { |a, b, c = 0| a == 7 && b == "x" }
p [0, pair].rindex { |*args| args.first.equal?(pair) }
p [0, pair].rindex { |a, b = ($row.clear; 0), c| c == "x" }
p $row
