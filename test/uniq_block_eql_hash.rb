# spinel: gc-stress
# Block-form uniq / uniq! deduplicates keys by hash/eql? (via sp_EqlSet),
# matching CRuby: 1 and 1.0 are distinct, -0.0 and 0.0 match, NaN does not
# match itself, custom hash/eql? is honored over ==, and tables grow cleanly
# past the inline slot count under GC stress.

def box(x)
  $box_flag ? x : 0
end
$box_flag = true

# 1 vs 1.0 (typed poly array and boxed receiver, uniq and uniq!)
p [1, 1.0, 1, 1.0].uniq { |x| x }
a = [1, 1.0, 1]
p a.uniq! { |x| x }
p a
p box([1, 1.0, 1, 1.0]).uniq { |x| x }
b = [1, 1.0]
p box(b).uniq! { |x| x }
p b

# -0.0 vs 0.0 and distinct NaN values
p [-0.0, 0.0].uniq { |x| x }.length
p [0.0 / 0.0, 0.0 / 0.0].uniq { |x| x }.length

# Nested array keys distinguish 1 and 1.0 by eql?
p [[1, 2], [1, 2.0], [1, 2]].uniq { |x| x }
p box([[1, 2], [1, 2.0], [1, 2]]).uniq { |x| x }

# Custom hash/eql? takes precedence over ==
class Key
  attr_reader :k
  def initialize(k)
    @k = k
  end
  def ==(_other)
    false
  end
  def eql?(other)
    other.is_a?(Key) && @k == other.k
  end
  def hash
    @k.hash
  end
end

p [1, 2, 1, 3, 2].uniq { |n| Key.new(n) }
p box([1, 2, 1, 3, 2]).uniq { |n| Key.new(n) }

# Hash#uniq with block
h = { a: 1, b: 1.0, c: 1 }
p h.uniq { |_k, v| v }

# Grow sp_EqlSet well past its inline slots (typed Int, typed Str, boxed)
ints = Array.new(200) { |i| i }
ints_dup = ints + ints
u_ints = ints_dup.uniq { |x| x }
p [u_ints.length, u_ints[0], u_ints[199]]

strs = Array.new(200) { |i| "item_#{i}" }
strs_dup = strs + strs
u_strs = strs_dup.uniq { |s| s }
p [u_strs.length, u_strs[0], u_strs[199]]

u_boxed = box(strs_dup).uniq { |s| s }
p [u_boxed.length, u_boxed[0], u_boxed[199]]

# uniq! growing past inline slots
m_ints = ints + ints
r_ints = m_ints.uniq! { |x| x }
p [r_ints.equal?(m_ints), m_ints.length]
p m_ints.uniq! { |x| x }
