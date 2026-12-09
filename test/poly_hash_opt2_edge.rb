# frozen_string_literal: true

def box(x)
  rand < 0 ? 0 : x
end

# ---- 1. Hash#<, <=, >, >= ----
puts "=== subset ==="
p({ 1 => :a } <= { 1.0 => :a })
p({ a: 1 } <= { a: 1.0 })
p({ a: 1 } < { a: 1.0 })
p({ a: 1 } >= { a: 1.0 })
p({ a: 1 } > { a: 1.0 })
p({} <= {})
p({} < {})
p({} >= {})
p({} > {})
p({} < { a: 1 })
p({ a: 1 } > {})

# Large hashes
big_a = {}
big_b = {}
500.times do |i|
  big_a["k#{i}"] = i
  big_b["k#{i}"] = i
end
p [:big_eq, big_a <= big_b, big_a < big_b, big_a >= big_b, big_a > big_b]
big_b["extra"] = 999
p [:big_sub, big_a <= big_b, big_a < big_b, big_b >= big_a, big_b > big_a]
big_a["k250"] = -1
p [:big_diff, big_a <= big_b, big_a < big_b]

# Cross-layout typed hashes (including nil values)
h_si = { "a" => 1, "b" => 2 }
h_si_nil = { "a" => 1, "b" => nil }
h_sp = { "a" => 1, "b" => 2, "c" => "x" }
h_sp_nil = { "a" => 1, "b" => nil, "c" => "x" }
h_ii = { 1 => 10, 2 => 20 }
h_ii_big = { 1 => 10, 2 => 20, 3 => 30 }
h_is = { 1 => "x", 2 => "y" }
h_ss = { "a" => "1", "b" => "2" }
h_pp = { "a" => 1, "b" => 2, 1 => :ok }
p [:cross_si_sp, h_si < h_sp, h_sp > h_si, h_si <= h_pp]
p [:cross_si_nil, h_si_nil < h_sp_nil, h_si_nil <= h_sp]
p [:cross_ii, h_ii < h_ii_big, h_ii <= h_is, h_ss <= h_si]

# compare_by_identity (via accepted Spinel ops, exercising rehash + sum([]))
class CbiKey
  attr_reader :n
  def initialize(n)
    @n = n
  end
  def hash
    @n.hash
  end
  def eql?(o)
    o.is_a?(CbiKey) && @n == o.n
  end
end

ck_a = CbiKey.new(1)
ck_b = CbiKey.new(1)
h_cbi = {}
h_cbi[ck_a] = 1
h_cbi.compare_by_identity
h_cbi[ck_b] = 2
p [:cbi_rehash_sum, h_cbi.compare_by_identity?, h_cbi.size, h_cbi[ck_a], h_cbi[ck_b], h_cbi.sum([]).size]

# NaN & self-comparison
nan_c = Float::NAN
n1 = 0.0 / 0.0
n2 = 0.0 / 0.0
h_nan_k = { nan_c => 1 }
h_nan_v = { a: n1 }
p [:nan_key, { nan_c => 1 } <= { nan_c => 1 }, h_nan_k <= h_nan_k, h_nan_k < h_nan_k]
p [:nan_val, { a: n1 } <= { a: n2 }, h_nan_v <= h_nan_v, h_nan_v < h_nan_v]

# Custom #hash/#eql?/#== mutating a or b mid-comparison
class MutDelA
  attr_accessor :armed
  def initialize(ha)
    @ha = ha
    @armed = false
  end
  def hash
    @ha.delete(:drop_me) if @armed
    42
  end
  def eql?(o)
    equal?(o)
  end
end

ha_mut = {}
hb_mut = {}
mk1 = MutDelA.new(ha_mut)
ha_mut[mk1] = 1
ha_mut[:drop_me] = 999
hb_mut[mk1] = 1
hb_mut[:other] = 2
pre_has_drop = ha_mut.key?(:drop_me)
mk1.armed = true
res_del_a = (ha_mut <= hb_mut)
p [:mut_del_a, pre_has_drop, res_del_a, ha_mut.key?(:drop_me)]

class MutAddB
  attr_accessor :armed
  def initialize(hb)
    @hb = hb
    @armed = false
  end
  def hash
    @hb[:added] = 777 if @armed
    42
  end
  def eql?(o)
    equal?(o)
  end
end

ha_mut2 = {}
hb_mut2 = {}
mk2 = MutAddB.new(hb_mut2)
ha_mut2[mk2] = 1
ha_mut2[:added] = 777
hb_mut2[mk2] = 1
hb_mut2[:other] = 2
pre_has_added = hb_mut2.key?(:added)
mk2.armed = true
res_add_b = (ha_mut2 <= hb_mut2)
p [:mut_add_b, pre_has_added, res_add_b, hb_mut2.key?(:added)]

class MutValEq
  def initialize(ha)
    @ha = ha
  end
  def ==(other)
    @ha.delete(:removed_by_eq)
    other == 10
  end
end

ha_mut3 = {}
hb_mut3 = { a: 10, extra: 2 }
ha_mut3[:a] = MutValEq.new(ha_mut3)
ha_mut3[:removed_by_eq] = 555
p [:mut_val_eq, ha_mut3 <= hb_mut3]

# Larger PolyPolyHash subset where first value's #== deletes half of the left hash
# (exercises lazy sp_raw_key_idx on live and deleted snapshot keys)
class BulkDelValEq
  def initialize(ha, n)
    @ha = ha
    @n = n
  end
  def ==(other)
    i = 1
    while i < @n
      @ha.delete(i)
      i += 2
    end
    other == 0
  end
end

ha_bulk = {}
hb_bulk = {}
ha_bulk[:trigger] = BulkDelValEq.new(ha_bulk, 100)
hb_bulk[:trigger] = 0
100.times do |i|
  ha_bulk[i] = (i % 2 == 0 ? i : -999)
  hb_bulk[i] = i
end
p [:mut_bulk_del_subset, ha_bulk <= hb_bulk, ha_bulk.size]

# >16-key PolyPolyHash where cb1 deletes a key (building sp_raw_key_idx),
# then cb2 deletes an interior key (shifting keys 6..19 and bumping mod_gen)
# while shifted key 10 differs in b -> must return false!
class ReorderCb1
  def initialize(ha)
    @ha = ha
  end
  def ==(other)
    @ha.delete(:drop1)
    other == 1
  end
end

class ReorderCb2
  def initialize(ha)
    @ha = ha
  end
  def ==(other)
    @ha.delete(5)
    other == 2
  end
end

ha_reord = {}
hb_reord = {}
ha_reord[:cb1] = ReorderCb1.new(ha_reord)
hb_reord[:cb1] = 1
ha_reord[:drop1] = -1
hb_reord[:drop1] = 0
ha_reord[:cb2] = ReorderCb2.new(ha_reord)
hb_reord[:cb2] = 2
20.times do |i|
  ha_reord[i] = i
  hb_reord[i] = (i == 10 ? 999 : i)
end
ha_reord[:last_key] = 99
hb_reord[:last_key] = 99
p [:mut_interior_shift_subset, ha_reord <= hb_reord]

# ---- 2. Pattern matching & Data#with ----
puts "=== pattern_match_and_data ==="
pm_h = {}
500.times { |i| pm_h[:"k#{i}"] = i }
pm_box = box(pm_h)
res = case pm_box
      in { k0:, k250:, k499: }
        [k0, k250, k499]
      else
        :no_match
      end
p [:pm_hit, res]

res2 = case pm_box
       in { k0:, missing_key: }
         :unexpected
       else
         :missed
       end
p [:pm_miss, res2]

Point = Data.define(:x, :y)
pt = Point.new(x: 1, y: 2)
kw_box = box({ x: 10 })
p [:data_with, pt.with(y: 20).to_h, pt.with(**kw_box).to_h]

# ---- 3. Hash#first ----
puts "=== first ==="
p [:first_empty, box({}).first]
p [:first_one, box({ a: 1 }).first]
p [:first_si, box({ "x" => 10, "y" => 20 }).first]
p [:first_ss, box({ "x" => "a", "y" => "b" }).first]
p [:first_is, box({ 1 => "a", 2 => "b" }).first]
p [:first_ii, box({ 1 => 10, 2 => 20 }).first]
p [:first_sp, box({ "x" => 10, "y" => "b" }).first]
p [:first_sym, box({ a: 1, b: "two" }).first]
p [:first_pp, box({ 1 => :one, "two" => 2 }).first]
big_f = {}
2000.times { |i| big_f[i] = i * 3 }
p [:first_big, box(big_f).first]

# ---- 4. Hash[] ----
puts "=== hash_brackets ==="
p [:hb_empty_splat, Hash[*[]]]
p [:hb_flat_sym, Hash[*[:a, 1, :b, 2, :a, 3]]]
p [:hb_flat_mix, Hash[*["a", 1, 2, :b]]]
begin
  Hash[*[:a, 1, :b]]
rescue ArgumentError => e
  p [:hb_odd, e.message]
end

p [:hb_pairs_empty, Hash[box([])]]
p [:hb_pairs_1_2, Hash[box([[:a], [:b, 2]])]]
p [:hb_pairs_mix, Hash[box([[1, "a"], ["b"]])]]

class PairToAry
  def to_ary
    [:from_to_ary, 42]
  end
end
p [:hb_pairs_to_ary, Hash[box([PairToAry.new, [:b, 2]])]]

begin
  Hash[box([[1, 2, 3]])]
rescue ArgumentError => e
  p [:hb_pairs_bad_len3, e.message]
end
begin
  Hash[box([[]])]
rescue ArgumentError => e
  p [:hb_pairs_bad_len0, e.message]
end
begin
  Hash[box([123])]
rescue ArgumentError => e
  p [:hb_pairs_bad_elem, e.message]
end

hd = Hash.new(99)
hd[:a] = 1
hd_copy = Hash[box(hd)]
p [:hb_strip_def, hd_copy, hd_copy.default, hd_copy[:missing]]

hp = Hash.new { |_h, k| k.to_s }
hp[:a] = 1
hp_copy = Hash[box(hp)]
p [:hb_strip_dproc, hp_copy, hp_copy.default_proc.nil?, hp_copy[:missing]]

h_pp_src = { 1 => :a, "b" => 2 }
p [:hb_hash_pp, Hash[box(h_pp_src)]]
h_si_src = { "x" => 10, "y" => 20 }
p [:hb_hash_si, Hash[box(h_si_src)]]

class EvilRangeEnd
  include Comparable
  attr_reader :n
  def initialize(n, arr)
    @n = n
    @arr = arr
  end
  def <=>(o)
    @n <=> o.n
  end
  def hash
    @arr.clear
    @n.hash
  end
  def eql?(o)
    o.is_a?(EvilRangeEnd) && @n == o.n
  end
end

src_flat = []
ev1 = EvilRangeEnd.new(1, src_flat)
src_flat.push(ev1..ev1, :first, :second, 2)
h_rf = Hash[*src_flat]
p [:hb_flat_obj_range, h_rf.size, h_rf[ev1..ev1], h_rf[:second], src_flat.size]

src_pairs = []
ev2 = EvilRangeEnd.new(2, src_pairs)
src_pairs.push([:p0, 10], [ev2..ev2, :p1])
h_rp = Hash[box(src_pairs)]
p [:hb_pairs_obj_range, h_rp.size, h_rp[:p0], h_rp[ev2..ev2], src_pairs.size]

# Hash[pairs] where key 0's #hash clears src_pairs before pair 1
src_pairs_clr = []
ev3 = EvilRangeEnd.new(3, src_pairs_clr)
src_pairs_clr.push([ev3..ev3, :first_only], [:skipped, 99])
h_rp_clr = Hash[box(src_pairs_clr)]
p [:hb_pairs_obj_range_clear, h_rp_clr.size, h_rp_clr[ev3..ev3], h_rp_clr[:skipped], src_pairs_clr.size]

# Hash[pairs] where key 0's #hash mutates state observed by pair 1's #to_ary
class LatePair
  def initialize(state)
    @state = state
  end
  def to_ary
    [:late, @state[0]]
  end
end
class MutStateKey
  attr_reader :n
  def initialize(n, state)
    @n = n
    @state = state
  end
  def hash
    @state[0] = :mutated
    @n.hash
  end
  def eql?(o)
    o.is_a?(MutStateKey) && @n == o.n
  end
end
hb_st = [:initial]
hb_mk = MutStateKey.new(1, hb_st)
h_ord = Hash[box([[hb_mk, 10], LatePair.new(hb_st)])]
p [:hb_pairs_order, h_ord[hb_mk], h_ord[:late]]

# ---- 5. Hash#compact ----
puts "=== compact ==="
p [:cmp_empty, box({}).compact]
p [:cmp_sym, box({ a: 1, b: nil, c: 3 }).compact]
p [:cmp_pp, box({ 1 => "a", "b" => nil, :c => false }).compact]
p [:cmp_si_nil, box({ "a" => 1, "b" => nil, "c" => 3 }).compact]

h_cmp_def = Hash.new(77)
h_cmp_def[:a] = 1
h_cmp_def[:b] = nil
h_cmp_def_r = box(h_cmp_def).compact
p [:cmp_def, h_cmp_def_r, h_cmp_def_r.default]

# compact on Symbol-keyed hash with Ruby Proc default_proc: detached from source & works for foreign key 123
h_cmp_dp = { a: 1, b: nil }
h_cmp_dp.default_proc = proc { |_hh, k| [:from_dp, k] }
c_dp = box(h_cmp_dp).compact
h_cmp_dp.default_proc = nil
p [:cmp_sym_dproc, c_dp[:a], c_dp[:missing], c_dp[123], c_dp.default_proc.nil?]

# compact on Hash.new { } default_proc: detached when source.default_proc = nil
h_cmp_blk = Hash.new { |_hh, k| [:blk_dp, k] }
h_cmp_blk[:a] = 1
h_cmp_blk[:b] = nil
c_blk = box(h_cmp_blk).compact
h_cmp_blk.default_proc = nil
p [:cmp_blk_dproc, c_blk[:a], c_blk[:missing], c_blk[123]]

# sparse hash compact (after deleting most entries)
h_sparse = {}
200.times { |i| h_sparse[:"k#{i}"] = (i == 199 ? 42 : nil) }
198.times { |i| h_sparse.delete(:"k#{i}") }
p [:cmp_sparse, box(h_sparse).compact]

class CountKey
  attr_reader :v
  @@hashes = 0
  def self.reset
    @@hashes = 0
  end
  def self.hashes
    @@hashes
  end
  def initialize(v)
    @v = v
  end
  def hash
    @@hashes += 1
    @v.hash
  end
  def eql?(o)
    o.is_a?(CountKey) && @v == o.v
  end
end

ck1 = CountKey.new(1)
ck2 = CountKey.new(2)
ck3 = CountKey.new(3)
h_ck = { ck1 => 10, ck2 => nil, ck3 => 30 }
CountKey.reset
h_ck_cmp = box(h_ck).compact
p [:cmp_count_hashes, CountKey.hashes, h_ck_cmp.size, h_ck_cmp[ck1], h_ck_cmp[ck3]]

# ---- 6. Hash#sum([]) ----
puts "=== sum_arr ==="
p [:sum_empty, box({}).sum([])]
p [:sum_init, box({ a: 1, b: 2 }).sum([:start])]
p [:sum_si, box({ "x" => 1, "y" => 2 }).sum([])]
p [:sum_pp, box({ 1 => :a, "b" => 2 }).sum([0])]

# ---- 7. Hash#slice ----
puts "=== slice ==="
p [:slice_basic, box({ a: 1, b: 2, c: 3 }).slice(:c, :missing, :a)]
p [:slice_si, box({ "a" => 1, "b" => 2 }).slice("b", "z")]
p [:slice_ii, box({ 1 => 10, 2 => 20 }).slice(2, 99)]
p [:slice_dup_keys, box({ a: 1, b: 2 }).slice(:a, :a)]

h_sl_def = Hash.new(42)
h_sl_def[:a] = 1
p [:slice_def, box(h_sl_def).slice(:a).default]

# Count #hash calls on slice: single probe + insert = 2 per hit, 1 per miss
ck_hit = CountKey.new(1)
ck_miss = CountKey.new(999)
h_sl_ck = { ck1 => 100 }
CountKey.reset
sl_ck = box(h_sl_ck).slice(ck_hit, ck_miss)
p [:slice_hash_calls, CountKey.hashes, sl_ck.size, sl_ck[ck1]]

# ---- 8. Hash#merge! with block ----
puts "=== merge_blk ==="
hm1 = box({ a: 1, b: 2 })
hm2 = box({ b: 20, c: 30 })
hm1.merge!(hm2) { |_k, o, n| o + n }
p [:merge_blk_basic, hm1]

h_mb1 = { ck1 => 10 }
h_mb2 = { ck1 => 20, ck2 => 30 }
CountKey.reset
box(h_mb1).merge!(box(h_mb2)) { |_k, o, n| o + n }
p [:merge_blk_hash_calls, CountKey.hashes, h_mb1[ck1], h_mb1[ck2]]

# merge! block deleting a colliding key (backward-shift invalidates hit -> fallback sp_PolyPolyHash_set)
class ColKey
  attr_reader :id
  def initialize(id)
    @id = id
  end
  def hash
    42
  end
  def eql?(o)
    o.is_a?(ColKey) && @id == o.id
  end
end
ck_c1 = ColKey.new(1)
ck_c2 = ColKey.new(2)
h_col = { ck_c1 => 1, ck_c2 => 2 }
box(h_col).merge!(box({ ck_c2 => 20 })) do |_k, o, n|
  h_col.delete(ck_c1)
  o + n
end
p [:merge_blk_del_collider, h_col.size, h_col[ck_c2], h_col.key?(ck_c1)]

# merge! block mutating array key + rehash
ak_m = [1]
h_ak = { ak_m => :old }
box(h_ak).merge!(box({ ak_m => :new })) do |k, o, n|
  k << 99
  [o, n]
end
h_ak.rehash
p [:merge_blk_mut_ak, h_ak.size, h_ak[[1, 99]]]

# merge! where #eql? mutates the matched destination value from 10 to 20 before block runs
class EqlMutVal
  attr_reader :n
  def initialize(n, h, target_k)
    @n = n
    @h = h
    @tk = target_k
  end
  def hash
    @n.hash
  end
  def eql?(o)
    @h[@tk] = 20 if @h
    o.is_a?(EqlMutVal) && @n == o.n
  end
end
h_em = {}
em1 = EqlMutVal.new(1, nil, nil)
em2 = EqlMutVal.new(1, h_em, em1)
h_em[em1] = 10
seen_em_old = nil
box(h_em).merge!(box({ em2 => 5 })) do |_k, o, n|
  seen_em_old = o
  o + n
end
p [:merge_eql_mut_val, seen_em_old, h_em[em1]]

# merge! where colliding K.eql?(A) deletes A (shifting B into A's slot) and returns false,
# then K.eql?(B) returns true -> block must see B's value 20 and incoming 5 -> 25
class CollideDelK
  attr_reader :id
  def initialize(id, h = nil, del_k = nil)
    @id = id
    @h = h
    @del_k = del_k
  end
  def hash
    42
  end
  def eql?(o)
    if @h && o.is_a?(CollideDelK) && o.id == :a
      @h.delete(@del_k)
      return false
    end
    o.is_a?(CollideDelK) && o.id == @id
  end
end
h_cd = {}
cd_a = CollideDelK.new(:a)
cd_b = CollideDelK.new(:b)
h_cd[cd_a] = 10
h_cd[cd_b] = 20
cd_in = CollideDelK.new(:b, h_cd, cd_a)
seen_cd = nil
box(h_cd).merge!(box({ cd_in => 5 })) do |_k, o, n|
  seen_cd = [o, n]
  o + n
end
p [:merge_collide_del_a_hit_b, seen_cd, h_cd.size, h_cd[cd_b], h_cd.key?(cd_a)]

# merge! where #eql? grows rh (moving the matched slot) and updates rh[o] = 30 before returning true
class EqlGrowK
  attr_reader :id
  def initialize(id, h = nil)
    @id = id
    @h = h
  end
  def hash
    77
  end
  def eql?(o)
    if @h
      20.times { |i| @h[:"g#{i}"] = i }
      @h[o] = 30
      return true
    end
    o.is_a?(EqlGrowK) && o.id == @id
  end
end
h_eg = {}
eg1 = EqlGrowK.new(1)
eg2 = EqlGrowK.new(1, h_eg)
h_eg[eg1] = 10
seen_eg = nil
box(h_eg).merge!(box({ eg2 => 5 })) do |_k, o, n|
  seen_eg = [o, n]
  o + n
end
p [:merge_eql_grow_true, seen_eg, h_eg.size, h_eg[eg1]]

# merge! where #eql? clears rh and returns false -> clean miss, inserts incoming value
class EqlClearFalseK
  attr_reader :id
  def initialize(id, h = nil)
    @id = id
    @h = h
  end
  def hash
    78
  end
  def eql?(o)
    if @h
      @h.clear
      return false
    end
    o.is_a?(EqlClearFalseK) && o.id == @id
  end
end
h_ecf = {}
ecf1 = EqlClearFalseK.new(1)
ecf2 = EqlClearFalseK.new(1, h_ecf)
h_ecf[ecf1] = 10
seen_ecf = nil
box(h_ecf).merge!(box({ ecf2 => 5 })) do |_k, o, n|
  seen_ecf = [o, n]
  o + n
end
p [:merge_eql_clear_false, seen_ecf, h_ecf.size, h_ecf[ecf2]]

# ---- 9. Hash#rehash ----
puts "=== rehash ==="
arr_k = [1]
h_rh = { arr_k => :val }
arr_k << 2
p [:before_rehash, h_rh[arr_k]]
h_rh.rehash
p [:after_rehash, h_rh[arr_k]]

h_rh_empty = {}
p [:rehash_empty, h_rh_empty.rehash]

h_rh_big = {}
200.times { |i| h_rh_big[[i]] = i }
h_rh_big.keys.each { |k| k << 0 }
h_rh_big.rehash
p [:rehash_big, h_rh_big.size, h_rh_big[[0, 0]], h_rh_big[[199, 0]]]

begin
  { a: 1 }.freeze.rehash
rescue FrozenError
  p [:rehash_frozen, :ok]
end

# ---- 10. Hash#invert ----
puts "=== invert ==="
p [:inv_si, { "a" => 1, "b" => 2 }.invert]
p [:inv_si_dup, { "a" => 1, "b" => 1 }.invert]
p [:inv_is, { 1 => "a", 2 => "b" }.invert]
p [:inv_is_dup, { 1 => "a", 2 => "a" }.invert]
p [:inv_si_nil, { "a" => 1, "b" => nil }.invert]
p [:inv_empty, {}.invert]
big_si = {}
200.times { |i| big_si["k#{i}"] = i }
inv_big = big_si.invert
p [:inv_big, inv_big.size, inv_big[0], inv_big[199]]
