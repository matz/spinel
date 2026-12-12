# Edge cases for hash equality, deletion, shift, rehash, slice, and merge.

$hide_flag = false
def hide(x)
  $hide_flag ? 1 : x
end

class CollideKey
  @@hash_calls = 0
  def self.hash_calls = @@hash_calls
  def self.reset_hash_calls
    @@hash_calls = 0
  end

  attr_accessor :id, :bucket
  def initialize(id, bucket = 7)
    @id = id
    @bucket = bucket
  end

  def hash
    @@hash_calls += 1
    @bucket
  end

  def eql?(other)
    other.is_a?(CollideKey) && @id == other.id
  end
end

class MutatingVal
  def initialize(target, action, log = nil, tag = nil)
    @target = target
    @action = action
    @log = log
    @tag = tag
  end

  def ==(other)
    @log << @tag if @log
    if @action == :clear
      @target.clear
    elsif @action == :delete_b
      @target.delete(:b)
    end
    true
  end
end

class MutatingMergeKey
  attr_reader :id
  def initialize(id, target = nil, del_key = nil)
    @id = id
    @target = target
    @del_key = del_key
  end

  def hash
    @id.hash
  end

  def eql?(other)
    if @target && @del_key
      @target.delete(@del_key)
    end
    other.is_a?(MutatingMergeKey) && @id == other.id
  end
end

# 1. Hash#== and Hash#eql? across String, Symbol, mixed, and cross-type hashes
s1 = { "a" => 1, "b" => "two", "c" => nil }
s2 = { "c" => nil, "a" => 1, "b" => "two" }
s3 = { "a" => 99, "b" => "two", "c" => nil }
s4 = { "a" => 1, "b" => "two", "c" => 0 }
s5 = { "a" => 1, "b" => "two" }
s6 = { "a" => 1.0, "b" => "two", "c" => nil }
p [:str_eq, s1 == s2, s1 == s3, s1 == s4, s1 == s5, s1 == s6, s1.eql?(s2), s1.eql?(s6)]

y1 = { a: 1, b: "two", c: nil }
y2 = { c: nil, b: "two", a: 1 }
y3 = { a: 99, b: "two", c: nil }
y4 = { a: 1, b: "two", d: nil }
y5 = { a: 1.0, b: "two", c: nil }
p [:sym_eq, y1 == y2, y1 == y3, y1 == y4, y1 == y5, y1.eql?(y2), y1.eql?(y5)]

m1 = { 1 => "one", "two" => 2, :three => nil, 4.5 => true }
m2 = { 4.5 => true, :three => nil, "two" => 2, 1 => "one" }
m3 = { 1 => "ONE", "two" => 2, :three => nil, 4.5 => true }
m4 = { 1 => "one", "two" => 2.0, :three => nil, 4.5 => true }
p [:mix_eq, m1 == m2, m1 == m3, m1 == m4, m1.eql?(m2), m1.eql?(m4)]

# Cross-variant equality (narrow typed hash vs mixed-value / mixed-key hash)
narrow_si = { "x" => 1, "y" => 2 }
wide_sp = { "x" => 1, "y" => "tmp" }
wide_sp["y"] = 2
wide_pp = { "x" => 1, 99 => 0 }
wide_pp.delete(99)
wide_pp["y"] = 2
p [:cross_eq, hide(narrow_si) == hide(wide_sp), hide(wide_sp) == hide(wide_pp), hide(narrow_si) == hide(wide_pp)]

# Sparse hashes (high capacity, few remaining entries)
sparse_a = { "k0" => "v0" }
sparse_b = { "k0" => "v0" }
i = 0
while i < 120
  sparse_a["k#{i}"] = (i % 2 == 0) ? i : "v#{i}"
  sparse_b["k#{i}"] = (i % 2 == 0) ? i : "v#{i}"
  i += 1
end
i = 2
while i < 120
  sparse_a.delete("k#{i}")
  sparse_b.delete("k#{i}")
  i += 1
end
p [:sparse_str_eq, sparse_a == sparse_b, sparse_a.size]
sparse_b["k1"] = "diff"
p [:sparse_str_neq, sparse_a == sparse_b]

# NaN values: the same NaN held in two hashes is == (two NaNs computed
# apart compare by their bits here: docs/limitations.md)
nan1 = 0.0 / 0.0
p [:nan_eq, { a: nan1 } == { a: nan1 }, { "a" => nan1 } == { "a" => nan1 }, { 1 => nan1, "b" => 2 } == { 1 => nan1, "b" => 2 }]

# Self-referential / cyclic hashes
cyc1 = {}
cyc1[:self] = cyc1
cyc2 = {}
cyc2[:self] = cyc2
cyc3 = { a: 1 }
cyc3[:self] = cyc3
cyc4 = { a: 2 }
cyc4[:self] = cyc4
p [:cyclic_sym, cyc1 == cyc2, cyc1.eql?(cyc2), cyc3 == cyc4]

pcyc1 = { 1 => "x" }
pcyc1["self"] = pcyc1
pcyc2 = { 1 => "x" }
pcyc2["self"] = pcyc2
p [:cyclic_mix, pcyc1 == pcyc2, pcyc1.eql?(pcyc2)]

# Custom == mutating receiver mid-comparison & insertion order
log = []
mut_a = {}
mut_a[:a] = MutatingVal.new(mut_a, :clear, log, :a)
mut_a[:b] = 2
mut_b = { a: 1, b: 999 }
p [:mut_clear_a, mut_a == mut_b, mut_a.size, log]

mut_c = {}
mut_d = { a: 1, b: 999 }
mut_c[:a] = MutatingVal.new(mut_d, :clear)
mut_c[:b] = 2
p [:mut_clear_b, mut_c == mut_d, mut_d.size]

log2 = []
sm_a = {}
sm_a["first"] = MutatingVal.new(sm_a, :none, log2, :first)
sm_a["second"] = 1
sm_b = { "first" => 1, "second" => 2 }
p [:str_order_cb, sm_a == sm_b, log2]

# compare_by_identity basics
ik1 = [1, 2]
ik2 = [1, 2]
ci = {}.compare_by_identity
ci[ik1] = :one
ci[ik2] = :two
p [:ident_basic, ci.compare_by_identity?, ci.size, ci[ik1], ci[ik2], ci.key?([1, 2])]

# 2. Hash#delete and Hash#shift with long collision chains (>64 shifts!)
keys80 = []
ch = {}
i = 0
while i < 80
  ck = CollideKey.new(i, 42)
  keys80 << ck
  ch[ck] = i * 10
  i += 1
end
# Delete first key -> forces 79-slot backward shift (exceeds 64-move buffer!)
d0 = ch.delete(keys80[0])
d40 = ch.delete(keys80[40])
d79 = ch.delete(keys80[79])
rem_ids = ch.keys.map { |k| k.id }
expected_ids = (1..39).to_a + (41..78).to_a
p [:collide_delete, d0, d40, d79, ch.size, rem_ids == expected_ids, ch[keys80[1]], ch[keys80[78]], ch.key?(keys80[40])]

# Boxed delete across all hash variants (present, absent, nil-valued, wrong-type, block)
bh_si = hide({ "a" => 1, "b" => 2 })
p [:del_si, bh_si.delete("a"), bh_si.delete("z"), bh_si.delete(1), bh_si.size]

bh_ss = hide({ "a" => "x", "b" => "y" })
p [:del_ss, bh_ss.delete("a"), bh_ss.delete("z"), bh_ss.delete(:a), bh_ss.size]

bh_is = hide({ 1 => "x", 2 => "y" })
p [:del_is, bh_is.delete(1), bh_is.delete(9), bh_is.delete("1"), bh_is.size]

bh_ii = hide({ 1 => 10, 2 => 20 })
p [:del_ii, bh_ii.delete(1), bh_ii.delete(9), bh_ii.delete(:k), bh_ii.size]

bh_sp = hide({ "a" => 1, "b" => nil, "c" => "z" })
p [:del_sp, bh_sp.delete("b") { |k| [:miss, k] }, bh_sp.delete("missing") { |k| [:miss, k] }, bh_sp.size]

bh_yp = hide({ a: 1, b: nil, c: "z" })
p [:del_yp, bh_yp.delete(:b) { |k| [:miss, k] }, bh_yp.delete(:missing) { |k| [:miss, k] }, bh_yp.size]

bh_pp = hide({ 1 => :one, "two" => nil, :three => 3 })
p [:del_pp, bh_pp.delete("two") { |k| [:miss, k] }, bh_pp.delete("two") { |k| [:miss, k] }, bh_pp.delete(1), bh_pp.size]

# Hash#shift: proves zero #hash calls on custom keys, drains 77-key collision chain in FIFO order
CollideKey.reset_hash_calls
shifted_ids = []
shifted_vals = []
bch = hide(ch)
while (pair = bch.shift)
  shifted_ids << pair[0].id
  shifted_vals << pair[1]
end
p [:shift_collide, CollideKey.hash_calls, shifted_ids == expected_ids, shifted_vals == expected_ids.map { |id| id * 10 }, shifted_vals[0], shifted_vals[-1], ch.size]

# Hash#shift across boxed hash variants
p [:shift_si, hide({ "a" => 1, "b" => 2 }).shift]
p [:shift_ss, hide({ "a" => "x", "b" => "y" }).shift]
p [:shift_is, hide({ 1 => "x", 2 => "y" }).shift]
p [:shift_ii, hide({ 1 => 10, 2 => 20 }).shift]
p [:shift_sp, hide({ "a" => nil, "b" => 2 }).shift]
p [:shift_yp, hide({ a: nil, b: 2 }).shift]

# Hash#shift on empty hashes with default value and default_proc (Ruby 4.0 returns nil)
h_def = Hash.new(:fallback)
h_proc = Hash.new { |_h, _k| :from_proc }
p [:shift_empty_defaults, hide(h_def).shift, hide(h_proc).shift, h_def.shift, h_proc.shift]

# FrozenError on delete, shift, rehash
fh_nonempty = { 1 => "a", "b" => 2 }.freeze
fh_empty = {}.freeze
errs = []
begin; hide(fh_nonempty).delete(1); rescue FrozenError; errs << :del_frozen; end
begin; hide(fh_nonempty).shift; rescue FrozenError; errs << :shift_frozen; end
begin; hide(fh_empty).shift; rescue FrozenError; errs << :shift_empty_frozen; end
begin; fh_nonempty.rehash; rescue FrozenError; errs << :rehash_frozen; end
p [:frozen_errors, errs]

# 3. Hash#rehash (mutated keys, collision collapse, empty, large)
rk1 = CollideKey.new(1, 10)
rk2 = CollideKey.new(2, 20)
rh = { rk1 => :first, rk2 => :second, "s" => 3 }
rk1.bucket = 99
rk2.bucket = 99
p [:before_rehash, rh.key?(rk1), rh.key?(rk2)]
rh.rehash
p [:after_rehash, rh[rk1], rh[rk2], rh["s"], rh.size]
# Two keys mutating to become eql? collapse on rehash
rk2.id = 1
rh.rehash
p [:rehash_collapse, rh.size, rh[rk1], rh["s"]]
empty_re = { 1 => "x" }
empty_re.clear
p [:rehash_empty, empty_re.rehash.size]

big_re = {}
i = 0
while i < 300
  big_re[(i % 2 == 0) ? i : "k#{i}"] = i
  i += 1
end
before_keys = big_re.keys
big_re.rehash
p [:rehash_big, big_re.size, big_re.keys == before_keys, big_re[0], big_re["k299"]]

# 4. Hash#slice (present, missing, nil-valued, duplicates, key order, mutable string key)
sl_src = { 1 => :one, "a" => nil, :b => 2, "c" => 3 }
bsl = hide(sl_src)
mut_k = +"a"
sl_res = bsl.slice(:b, mut_k, :missing, 1, :b)
mut_k << "!"
p [:slice_basic, sl_res.keys, sl_res[:b], sl_res["a"], sl_res.key?("a"), sl_res[1], sl_res.key?(:missing)]
p [:slice_empty, bsl.slice, hide({}).slice(1, 2)]
p [:slice_typed, hide({ "x" => 1, "y" => 2 }).slice("y", "z", "x").to_a]

# 5. Hash#merge (empty+large, large+empty, overlapping, non-mutating, mutating key callback)
ma = { 1 => "a", "x" => 10, :k => true }
mb = { "x" => 20, 2 => "b", :k => false }
mc = ma.merge(mb)
p [:merge_basic, mc.to_a, ma["x"], ma.size, mb.size]

m_empty = { 1 => "a" }
m_empty.clear
m_big = {}
i = 0
while i < 200
  m_big[(i % 2 == 0) ? i : "m#{i}"] = i
  i += 1
end
p [:merge_empty_big, m_empty.merge(m_big).size, m_big.merge(m_empty).size]

# Custom key whose #eql? mutates other hash during merge
mk_del = MutatingMergeKey.new(2)
mk_b = {}
mk_a = { MutatingMergeKey.new(1) => :a1 }
mk_trigger = MutatingMergeKey.new(1, mk_b, mk_del)
mk_b[mk_trigger] = :b1
mk_b[mk_del] = :b2
mk_b[MutatingMergeKey.new(3)] = :b3
mk_res = mk_a.merge(mk_b)
p [:merge_mut_cb, mk_res.keys.map { |k| k.id }, mk_res.values, mk_b.size]

# 6. Regression: def eql?-only value mutating receiver during Hash#eql?
class MutatingEqlOnly
  def initialize(target, del_key)
    @target = target
    @del_key = del_key
  end

  def eql?(other)
    @target.delete(@del_key)
    true
  end
end

me_a = {}
me_a[:a] = MutatingEqlOnly.new(me_a, :a)
me_a[:b] = 2
me_b = { a: 1, b: 2 }
p [:eql_only_mut_self_sym, me_a.eql?(me_b), me_a.keys]

me_a2 = {}
me_a2[:a] = MutatingEqlOnly.new(me_a2, :b)
me_a2[:b] = 2
me_b2 = { a: 1, b: 999 }
p [:eql_only_mut_next_sym, me_a2.eql?(me_b2), me_a2.keys]

me_sa = {}
me_sa["a"] = MutatingEqlOnly.new(me_sa, "b")
me_sa["b"] = 2
me_sb = { "a" => 1, "b" => 999 }
p [:eql_only_mut_str, me_sa.eql?(me_sb), me_sa.keys]

# 7. Regression: nested Hash key with def hash/eql? deleting outer key during ==
class NestedHashMutKey
  attr_reader :id
  attr_accessor :armed
  def initialize(id, outer = nil, del_key = nil)
    @id = id
    @outer = outer
    @del_key = del_key
    @armed = false
  end

  def hash
    @outer.delete(@del_key) if @armed && @outer && @del_key
    @id.hash
  end

  def eql?(other)
    @outer.delete(@del_key) if @armed && @outer && @del_key
    other.is_a?(NestedHashMutKey) && @id == other.id
  end
end

nh_outer_a = {}
nk1_mut = NestedHashMutKey.new(1, nh_outer_a, :second)
nk2 = NestedHashMutKey.new(1)
nh_outer_a[:first] = { nk1_mut => :v }
nh_outer_a[:second] = 10
nh_outer_b = { first: { nk2 => :v }, second: 20 }
nk1_mut.armed = true
p [:nested_key_mut_sym, nh_outer_a == nh_outer_b, nh_outer_a.keys]

# 8. Regression: rehash key whose #hash triggers GC.start (and clears/allocates)
class GcRehashKey
  attr_accessor :bucket, :id
  def initialize(id, bucket, trigger = false)
    @id = id
    @bucket = bucket
    @trigger = trigger
  end

  def hash
    if @trigger
      tmp = []
      j = 0
      while j < 50
        tmp << "alloc_#{j}"
        j += 1
      end
      GC.start
    end
    @bucket
  end

  def eql?(other)
    other.is_a?(GcRehashKey) && @id == other.id
  end
end

gck1 = GcRehashKey.new(1, 5, false)
gck2 = GcRehashKey.new(2, 6, false)
gch = { gck1 => +"val1", gck2 => +"val2" }
gck1.bucket = 77
gck2.bucket = 77
gck1_live = GcRehashKey.new(1, 77, true)
gch2 = { gck1_live => +"kept1", GcRehashKey.new(2, 77, true) => +"kept2" }
gch2.rehash
p [:rehash_gc_start, gch2.size, gch2[gck1_live]]

# 9. Regression: colliding key whose #eql? mutates receiver during Hash#delete
class MutatingDeleteKey
  attr_reader :id
  def initialize(id, target = nil, mode = nil, arg = nil)
    @id = id
    @target = target
    @mode = mode
    @arg = arg
    @fired = false
  end

  def hash
    42
  end

  def eql?(other)
    match = other.is_a?(MutatingDeleteKey) && @id == other.id
    if @target && !@fired
      if @mode == :clear_on_match && match
        @fired = true
        @target.clear
      elsif @mode == :del_other_on_match && match
        @fired = true
        @target.delete(@arg)
      elsif @mode == :del_other_on_miss && !match
        @fired = true
        @target.delete(@arg)
      elsif @mode == :grow_on_match && match
        @fired = true
        j = 0
        while j < 40
          @target[j] = j
          j += 1
        end
      elsif @mode == :clear_reinsert_on_match && match
        @fired = true
        @target.clear
        @target[@arg] = :reinserted
      end
    end
    match
  end
end

# 9a. #eql? clears receiver and returns true (receiver stays empty and consistent)
dh_clr = {}
i = 0
while i < 20
  dh_clr[MutatingDeleteKey.new(i)] = i * 10
  i += 1
end
dk_clr = MutatingDeleteKey.new(0, dh_clr, :clear_on_match)
clr_res = hide(dh_clr).delete(dk_clr)
dh_clr[:after] = 99
p [:del_eql_clear_true, clr_res, dh_clr.size, dh_clr[:after]]

# 9b. #eql? deletes an earlier colliding key on match (shifting matched slot)
dh_sh = {}
ks_sh = []
i = 0
while i < 20
  k = MutatingDeleteKey.new(i)
  ks_sh << k
  dh_sh[k] = i * 10
  i += 1
end
dk_sh = MutatingDeleteKey.new(1, dh_sh, :del_other_on_match, ks_sh[0])
sh_res = hide(dh_sh).delete(dk_sh)
p [:del_eql_shift_true, sh_res, dh_sh.size, dh_sh.key?(ks_sh[0]), dh_sh.key?(ks_sh[1]), dh_sh[ks_sh[2]]]

# 9c. #eql? deletes an earlier colliding key on miss, then matches shifted key
dh_sh2 = {}
ks_sh2 = []
i = 0
while i < 20
  k = MutatingDeleteKey.new(i)
  ks_sh2 << k
  dh_sh2[k] = i * 10
  i += 1
end
dk_sh2 = MutatingDeleteKey.new(1, dh_sh2, :del_other_on_miss, ks_sh2[0])
sh2_res = hide(dh_sh2).delete(dk_sh2)
p [:del_eql_shift_miss, sh2_res, dh_sh2.size, dh_sh2.key?(ks_sh2[0]), dh_sh2.key?(ks_sh2[1]), dh_sh2[ks_sh2[2]]]

# 9d. #eql? grows receiver on match
dh_gr = {}
k_gr = MutatingDeleteKey.new(1)
dh_gr[k_gr] = :grown_val
dk_gr = MutatingDeleteKey.new(1, dh_gr, :grow_on_match)
gr_res = hide(dh_gr).delete(dk_gr)
p [:del_eql_grow_true, gr_res, dh_gr.size, dh_gr.key?(k_gr), dh_gr[39]]

# 9e. #eql? clears and re-inserts the same key on match
dh_ri = {}
ks_ri = []
i = 0
while i < 20
  k = MutatingDeleteKey.new(i)
  ks_ri << k
  dh_ri[k] = i * 10
  i += 1
end
dk_ri = MutatingDeleteKey.new(0, dh_ri, :clear_reinsert_on_match, ks_ri[0])
ri_res = hide(dh_ri).delete(dk_ri)
p [:del_eql_clear_reinsert, ri_res, dh_ri.size, dh_ri.empty?]

# 10. Dense receiver merge: overwrite-only at capacity boundary vs adding new keys
dense_a = {}
i = 0
while i < 32
  dense_a[(i % 2 == 0) ? i : "dk#{i}"] = i
  i += 1
end
ow_b = { 0 => 100, "dk1" => 101 }
ow_m = dense_a.merge(ow_b)
add_b = { 0 => 200, "new_k1" => 301, 999 => 302 }
add_m = dense_a.merge(add_b)
p [:merge_dense_boundary, ow_m.size, ow_m[0], ow_m["dk1"], ow_m["dk31"], add_m.size, add_m[0], add_m["new_k1"], add_m[999]]


