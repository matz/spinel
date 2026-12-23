# A reopened Array#<=> that is only ever called with Arrays (its parameter
# typed as one) answers for sort, min, max and a Range too.
class Array
  def <=>(o)
    return nil unless o.is_a?(Array)
    o.size <=> size
  end
end
xs = [[1], [2, 2, 2], [3, 3]]
p xs.sort, xs.max, xs.min, ([1] <=> [1, 2])
p Range.new([1, 2], [1]).cover?([3, 3, 3]) rescue p $!
p [["a"], ["b", "c"]].sort, [[1.0], [2.0, 3.0]].max
p [[:a], [:b, :c]].sort
p [[1], ["x", 2], [3, 3, 3]].sort
h = [{a: 1}, 1].first
p((Range.new([1], h) rescue $!.message))
p [[1], [2, 2]].minmax, [[5], [1, 1]].sort { |x, y| x <=> y }
