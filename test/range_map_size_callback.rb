class Range
  def each
    yield 9
    :finished
  end
  def size
    p :size
    42
  end
end

class Visible
  def __to_range_map_each = :ok
end

e = (1..3).map
p :ready
p e.size, e.size
p e.each { |x| x * 2 }
p (1..3).collect.to_a
p Visible.instance_methods(false).include?(:__to_range_map_each)
p Visible.new.public_methods(false).include?(:__to_range_map_each)
