# spinel: gc-stress
# Block-form uniq / uniq! deduplicates keys by hash/eql? (via sp_EqlSet),
# matching CRuby: 1 and 1.0 are distinct, -0.0 and 0.0 match, a NaN held
# twice is one, custom hash/eql? is honored over ==, and tables grow cleanly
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

# -0.0 vs 0.0 and one NaN held twice
nan = 0.0 / 0.0
p [-0.0, 0.0].uniq { |x| x }.length
p [nan, nan].uniq { |x| x }.length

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

class FreezeKey
  attr_reader :v
  def initialize(target, v)
    @target = target
    @v = v
  end
  def hash
    @target.freeze if @v == 2
    @v.hash
  end
  def eql?(other)
    other.is_a?(FreezeKey) && @v == other.v
  end
end

pre_frozen = [1, 2, 1].freeze
ran = false
begin
  pre_frozen.uniq! { |x| ran = true; x }
  p :no_error
rescue FrozenError
  p [:pre_frozen, ran, pre_frozen]
end

f_typed = [1, 2, 1]
begin
  f_typed.uniq! { |x| FreezeKey.new(f_typed, x) }
  p :no_error
rescue FrozenError
  p [:typed_freeze_dup, f_typed]
end

f_typed_nodup = [1, 2, 3]
p [f_typed_nodup.uniq! { |x| FreezeKey.new(f_typed_nodup, x) }, f_typed_nodup]

f_boxed = [1, "b", 1]
begin
  box(f_boxed).uniq! { |x| FreezeKey.new(f_boxed, x == "b" ? 2 : x) }
  p :no_error
rescue FrozenError
  p [:boxed_freeze_dup, f_boxed]
end

f_boxed_nodup = [1, "b", 3]
p [box(f_boxed_nodup).uniq! { |x| FreezeKey.new(f_boxed_nodup, x == "b" ? 2 : x) }, f_boxed_nodup]

mut_u = [1, "b"]
p [box(mut_u).uniq { |x| mut_u[0] = 9; x }, mut_u]

mut_b = [1, "b", 1]
p [box(mut_b).uniq! { |x| mut_b[0] = 9; x }, mut_b]

clr_boxed = [1, 2, 3]
p [box(clr_boxed).uniq! { |x| clr_boxed.clear if x == 3; x }, clr_boxed]

push_boxed = [1, 2]
p [box(push_boxed).uniq! { |x| push_boxed << 5 if x == 1; x }, push_boxed]
