# `x = (@data[i] = begin ... end)` whose right side rebinds @data: the
# receiver is read before the right side runs, so the store goes into
# the Array read first, as in CRuby.
class Box
  def initialize(d) = @data = d
  def put(i, nd, v)
    x = (@data[i] = begin
      @data = nd
      v
    end)
    [@data, x]
  end
end
p Box.new(["a", "b", "c"]).put(1, ["z", "y", "x"], "r")
p Box.new([1, 2, 3]).put(1, [7, 8, 9], 5)
p Box.new([1, "b", :c]).put(1, [7, "y", :x], "r")
p Box.new([1.5, 2.5]).put(0, [7.5, 8.5], 0.5)

class Keep
  def initialize = @data = ["a", "b"]
  def put
    old = @data
    x = (@data[0] = begin
      @data = ["n", "m"]
      "r"
    end)
    [old, @data, x]
  end
end
p Keep.new.put
