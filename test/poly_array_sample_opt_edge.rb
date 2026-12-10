# Edge tests for Round-2 PR 11:
# - O(k) Array#sample(k) (sp_poly_arr_sample_n & sp_poly_sample_n_r)
# - Bulk sp_poly_insert_n, head-slack reuse in PolyArray#insert / #delete_at
# - Bulk new_cap + memcpy across PolyArray builders

def box(x)
  [x, :sentinel][0]
end

def check_sample_props(src, res, k)
  expected_len = k > src.length ? src.length : k
  ok_len = res.length == expected_len
  ok_uniq = res.uniq.length == res.length
  ok_sub = (res - src).empty?
  ok_full = (expected_len == src.length) ? (res.sort_by { |e| e.to_s } == src.sort_by { |e| e.to_s }) : true
  [ok_len, ok_uniq, ok_sub, ok_full]
end

# ---- 1. Array#sample(k) ----
empty_p = box([])
small_p = box([1, "a", :b, 2.5, "c"])
single_p = box([:only])
pair_p = box([:first, "second"])
large_p = box((0...2000).map { |i| i.even? ? i : "s#{i}" })
large_i = box((0...2000).to_a)
large_s = box((0...2000).map { |i| "k#{i}" })

[0, 1, 2, 5, 10].each do |k|
  p check_sample_props([], empty_p.sample(k), k)
  p check_sample_props([], empty_p.sample(k, random: Random.new(42)), k)
end

[0, 1, 2, 5].each do |k|
  p check_sample_props([:only], single_p.sample(k), k)
  p check_sample_props([:first, "second"], pair_p.sample(k), k)
  p check_sample_props([1, "a", :b, 2.5, "c"], small_p.sample(k), k)
end

[0, 1, 2, 5, 50, 1000, 2000, 2010].each do |k|
  p check_sample_props(large_p, large_p.sample(k), k)
  p check_sample_props(large_i, large_i.sample(k), k)
  p check_sample_props(large_s, large_s.sample(k), k)
  r1 = large_p.sample(k, random: Random.new(42))
  r2 = large_p.sample(k, random: Random.new(42))
  p [check_sample_props(large_p, r1, k), r1 == r2]
  ri1 = large_i.sample(k, random: Random.new(42))
  ri2 = large_i.sample(k, random: Random.new(42))
  p [check_sample_props(large_i, ri1, k), ri1 == ri2]
  rs1 = large_s.sample(k, random: Random.new(42))
  rs2 = large_s.sample(k, random: Random.new(42))
  p [check_sample_props(large_s, rs1, k), rs1 == rs2]
end

# Negative k raises ArgumentError
begin
  large_p.sample(-1)
rescue ArgumentError => e
  p [e.class, e.message]
end
begin
  large_p.sample(-5, random: Random.new(42))
rescue ArgumentError => e
  p [e.class, e.message]
end

# ---- 2. Bulk insert_n, unshift(*xs), head-slack reuse, delete_at ----
# Front, middle, end, negative index, past-end nil-fill on PolyArray
a = box([10, "b", :c])
a.unshift(:x, :y, :z)
p a
a.insert(2, "m1", "m2")
p a
a.insert(-1, :tail1, :tail2)
p a
a.insert(-3, :neg1, :neg2)
p a
a.insert(a.length + 3, :pad1, :pad2)
p a

# Out-of-range negative index raises IndexError
begin
  box([1, "a"]).insert(-10, :x, :y)
rescue IndexError => e
  p e.class
end

# Self-aliasing: a.unshift(*a) and a.insert(1, *a)
sa = box([1, "two", :three])
sa.unshift(*sa)
p sa
sa2 = box([1, "two", :three])
sa2.insert(1, *sa2)
p sa2

# Typed arrays through boxed bulk insert_n (including nil elements and self-aliasing)
ti = box([10, 20, 30])
ti.unshift(1, 2, 3)
p ti
ti.insert(2, nil, 99)
p ti
ti.insert(ti.length + 2, 77, 88)
p ti
ti_self = box([1, 2, 3])
ti_self.unshift(*ti_self)
p ti_self

tf = box([1.5, 2.5])
tf.unshift(0.5, nil)
p tf
tf.insert(5, 9.5, 10.5)
p tf

ts = box(["a", "b"])
ts.unshift("x", "y")
p ts
ts.insert(2, nil, "z")
p ts

# Frozen array raises FrozenError even with 0 args
fa = box([1, "a"].freeze)
begin
  fa.unshift
rescue FrozenError => e
  p e.class
end
begin
  fa.insert(0)
rescue FrozenError => e
  p e.class
end
begin
  fa.insert(0, :x, :y)
rescue FrozenError => e
  p e.class
end

# Head-slack reuse: inline array (<= 8) and heap array (> 8)
inl = [1, "a", :b, 4, "e"]
p inl.shift
p inl.shift
inl.unshift(:new1)
inl.unshift(:new0)
p inl
# Trigger growth after shift (tests SP_ARR_REBASE before grow_to)
inl2 = [1, "a", :b, 4, "e", 6, "g", :h]
p inl2.shift
p inl2.shift
inl2.insert(2, :mid)
inl2.insert(0, :h1)
inl2.insert(0, :h2)
inl2.insert(0, :h3)
p inl2

# Heap array shift + single/bulk unshift + mid insert + delete_at(0)
hp = (0...20).map { |i| i.even? ? i : "s#{i}" }
5.times { hp.shift }
hp.unshift(:u1)
hp.unshift(:u2)
p [hp.length, hp[0], hp[1], hp[2], hp[-1]]
hp_box = box(hp)
hp_box.unshift(:b1, :b2, :b3) # uses head slack!
p [hp_box.length, hp_box[0], hp_box[1], hp_box[2], hp_box[3]]
# More bulk unshift exceeding head slack -> rebase + shift
hp_box.unshift(:c1, :c2, :c3, :c4, :c5)
p [hp_box.length, hp_box[0], hp_box[4], hp_box[5]]

# delete_at(0) on inline, 1-elem, heap, mid, negative, oob, frozen
d_inl = [1, "b", :c, 4]
p d_inl.delete_at(0)
d_inl.unshift(:reused)
p d_inl
p d_inl.delete_at(2)
p d_inl.delete_at(-1)
p d_inl.delete_at(99)
p d_inl

d_one = ["only", 1]
p d_one.delete_at(0)
p d_one.delete_at(0)
p d_one

d_hp = (0...15).map { |i| i.even? ? i : "x#{i}" }
p d_hp.delete_at(0)
p d_hp.delete_at(0)
d_hp.unshift(:back)
p [d_hp.length, d_hp[0], d_hp[1], d_hp[-1]]

d_frz = [1, "a"].freeze
p d_frz.delete_at(5)
begin
  d_frz.delete_at(0)
rescue FrozenError => e
  p e.class
end

# ---- 3. PolyArray builders ----
p_base = (0...20).map { |i| i.even? ? i : "v#{i}" }
p_base.shift
p_base.shift
p_dup = p_base.dup
p [p_dup == p_base, p_dup.length, p_dup[0], p_dup[-1]]
p p_base.slice(2, 4)
p p_base.slice(-3, 10)
p p_base.slice(100, 5)
p p_base.slice(0, 0)

# + (concat non-mutating)
p_other = [:a, :b, :c]
p_sum = p_base + p_other
p [p_sum.length, p_sum[0], p_sum[-4], p_sum[-1]]

# * (repeat with doubling memcpy)
rep_src = [1, "x", :y]
[0, 1, 2, 5, 100].each do |k|
  r = rep_src * k
  p [r.length, r.first, r.last, r == Array.new(k) { rep_src }.flatten(1)]
end
p ([] * 100)
begin
  p(rep_src * -1)
rescue ArgumentError => e
  p [e.class, e.message]
end

# concat (mutating), including self-concat & shifted receiver & frozen
c1 = [1, "a", :b, 4, "e", 6, :g, 8, "i", 10]
c1.shift
c1.shift
c1.concat([:x, :y])
p c1
c_self = [1, "a", :b, 4, "e", 6, :g, 8, "i", 10]
c_self.shift
c_self.concat(c_self)
p [c_self.length, c_self[0], c_self[8], c_self[9], c_self[-1]]
c_frz = [1, "a"].freeze
begin
  c_frz.concat([])
rescue FrozenError => e
  p e.class
end

# replace, including self-replace, frozen self-replace, shifted receiver, typed source
rp = [1, "a", :b, 4, "e", 6, :g, 8, "i", 10]
rp.shift
rp.shift
rp.replace([:only1, :only2])
p rp
rp.replace((0...15).map { |i| i.even? ? i : "r#{i}" })
p [rp.length, rp[0], rp[-1]]
p rp.replace(rp).equal?(rp)
rp_frz = [1, "a"].freeze
begin
  rp_frz.replace(rp_frz)
rescue FrozenError => e
  p e.class
end
rp2 = [1, "a"]
rp2.replace([10, 20, 30])
p rp2

# uniq! (shifted receiver, no dups, with dups, frozen)
u1 = [1, "a", 1, "b", "a", :c, :c, 2, 3, 4, 5]
u1.shift
p u1.uniq!
p u1.uniq!
u_frz = [1, "a", 1].freeze
begin
  u_frz.uniq!
rescue FrozenError => e
  p e.class
end

# zip
z1 = [1, "a", :b]
z2 = [10, 20]
z3 = [:x, :y, :z, :w]
p z1.zip(z2, z3)
p box([1, "a"]).zip([1, 2], [3, 4], [5, 6], [7, 8], [9, 10], [11, 12], [13, 14], [15, 16])

# product (including > 8 arity exceeding inline tuple and > SP_ARY_MAX_SIZE guard)
p [1, "a"].product([:x, :y], [10, 20])
p [1, "a"].product([])
p [1, "a"].product([2], [3], [4], [5], [6], [7], [8], [9])
begin
  [1, 2].product(*Array.new(60) { [1, 2] })
  p false
rescue ArgumentError, RangeError
  p true
end

# sort_by
sb = ["banana", "fig", "apple", "kiwi", "date"].map { |s| [s, s.length] }
p sb.sort_by { |pair| [pair[1], pair[0]] }

# Typed <-> poly conversions (with and without nils)
ia = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
ia_nil = [1, nil, 3, nil, 5]
fa_t = [1.5, 2.5, 3.5]
fa_nil = [1.5, nil, 3.5]
sa_t = ["aa", "bb", "cc"]
p (ia + [:p])
p (ia_nil + [:p])
p (fa_t + [:p])
p (fa_nil + [:p])
p (sa_t + [:p])
