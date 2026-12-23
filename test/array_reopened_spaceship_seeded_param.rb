# A reopened Array#<=> whose parameter is seeded Array[untyped] takes an
# Array of any kind (an Array of Integers too) for sort, max and a Range.
class Array
  #: (Array[untyped]) -> Integer
  def <=>(o)
    o.size <=> size
  end
end
p [[1], [2, 2, 2], [3, 3]].sort, [["a"], [1, 2]].max
p Range.new([1], [1, 2]).to_s
