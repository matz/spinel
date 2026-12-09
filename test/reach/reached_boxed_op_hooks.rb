# Boxed operator and protocol calls keep their dispatchers and hooks: sort
# (<=>), boxed +, boxed []=, coerce, Hash key hash/eql?, Array#include? ==,
# and Comparable derived ==.
# present: sp_user_binop_dispatch sp_obj_cmp_dispatch sp_user_eql_dispatch sp_user_aset_dispatch sp_user_coerce_dispatch sp_gen_obj_hash sp_gen_obj_eql sp_obj_eq_dispatch
class Box
  include Comparable
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def +(other)
    Box.new(@v + (other.is_a?(Box) ? other.v : other))
  end
  def <=>(other)
    other.is_a?(Box) ? (@v <=> other.v) : nil
  end
  def [](k)
    @v + k
  end
  def []=(k, val)
    @v = k + val
  end
  def coerce(other)
    [Box.new(other), self]
  end
  def eql?(other)
    other.is_a?(Box) && @v == other.v
  end
  def hash
    @v.hash
  end
end

class EqOnly
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def ==(other)
    other.is_a?(EqOnly) && @v == other.v
  end
end

arr = [Box.new(3), Box.new(1), Box.new(2), 99].select { |x| x.is_a?(Box) }
puts arr.sort.map { |x| x.v }.join(",")
puts (arr[0] + arr[1]).v
arr[0][10] = 5
puts arr[0].v
b2 = [Box.new(7), "x"][0]
puts (5 + b2).v
h = {}
h[Box.new(10)] = :ten
h[Box.new(10)] = :ten2
puts h.size
puts h[Box.new(10)]
eqs = [EqOnly.new(1), EqOnly.new(2), "z"]
puts eqs.include?(EqOnly.new(2))
puts eqs.include?(EqOnly.new(3))
puts [Box.new(4), "x"][0] == Box.new(4)
puts [Box.new(4), "x"][0] == Box.new(5)
