# with_index after a blockless walk takes a block with _1 and _2, it, or no
# parameters, as it takes |x, i|.
class Totals
  def initialize
    @a = [5, 6]
  end

  def by_place
    @a.group_by.with_index { _2 + @a.size }
  end
end

a = [3, 4, 1]
k = 10
p a.group_by.with_index(1) { _1 + _2 }
p a.group_by.with_index { it > 2 }
p a.group_by.each_with_index { _2 }
p a.filter_map.with_index { _1 * k if _2 > 0 }
p a.filter_map.with_index { it + 1 }
p a.partition.with_index { next true if _2 == 0; _1 > 3 }
p a.min_by.with_index { -_2 }
p a.max_by.with_index { _1.to_s }
p a.minmax_by.with_index { it }
p a.find.with_index { _2 == 1 }
p a.detect.with_index(2) { _2 == 4 }
p [[1, 2], [3, 4]].flat_map.with_index { _1 + [_2] }
p [[1, 2], [3, 4]].group_by.with_index { _1 }
p [[1, 2], [3, 4]].find.with_index { it.sum > 3 }
p ["a", 1, :b].partition.with_index { _1.is_a?(String) || _2 == 2 }
p a.group_by.with_index { [4, 5].filter_map.with_index { _1 * _2 } }
n = 0
p a.partition.with_index { n += 1; n > 1 }
p a.group_by.with_index { true }
p Totals.new.by_place
