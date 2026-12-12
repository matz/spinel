# frozen_string_literal: true
require "ostruct"

def box_val(x)
  [x, 0][0]
end

# 1. Homogeneous typed hashes (Integer/String keys and values):
#    nil values, dup (empty/dense/sparse), merge, replace (incl. self-replace),
#    ==, value?(nil), delete, keys, values, clear

# Integer-to-Integer hash (with nil values)
ii = Hash.new(99)
i = 0
while i < 40
  ii[i] = (i % 7 == 0) ? nil : i * 2
  i += 1
end
p [:ii_len, ii.length, ii.value?(box_val(nil)), ii.value?(4), ii.value?(999), ii[999]]
ii_dup = ii.dup
p [:ii_dup_eq, ii == ii_dup, ii == ii, ii_dup[999], ii_dup.keys == ii.keys, ii_dup.values == ii.values]
ii_dup[0] = 123
p [:ii_dup_indep, ii[0], ii_dup[0], ii == ii_dup]

# Sparse-after-delete dup & eq & has_value?
ii_sp = Hash.new(77)
i = 0
while i < 64
  ii_sp[i] = (i == 61) ? nil : i + 10
  i += 1
end
i = 0
while i < 60
  ii_sp.delete(i)
  i += 1
end
ii_sp_dup = ii_sp.dup
p [:ii_sp, ii_sp.keys, ii_sp.values, ii_sp == ii_sp_dup, ii_sp.value?(box_val(nil)), ii_sp.value?(70), ii_sp.value?(10), ii_sp_dup[999]]
p [:ii_del_nil, ii_sp.delete(61), ii_sp.value?(box_val(nil)), ii_sp.delete(61)]
ii_sp_dup2 = ii_sp.dup
p [:ii_sp_dup2_nil, ii_sp_dup2.value?(box_val(nil)), ii_sp_dup2 == ii_sp]

# Self-replace & replace & merge & self-merge & empty dup
ii_r = { 1 => 10, 2 => 20 }
ii_r.replace(ii_r)
p [:ii_self_replace, ii_r.keys, ii_r.values]
ii_r.replace({ 5 => 50, 6 => 60 })
p [:ii_replace, ii_r.keys, ii_r.values]
ii_m = ii_r.merge({ 6 => 61, 7 => 70 })
p [:ii_merge, ii_m.keys, ii_m.values, ii_r[6]]
ii_sm = ii_r.merge(ii_r)
p [:ii_self_merge, ii_sm == ii_r, ii_sm.equal?(ii_r)]
ii_empty = Hash.new(42)
ii_empty[1] = 1
ii_empty.clear
p [:ii_empty_dup, ii_empty.dup.length, ii_empty.dup[9], ii_empty.value?(box_val(nil))]

# String-to-Integer hash (with nil values + delete order > 20)
si = Hash.new(55)
i = 0
while i < 40
  si["k#{i}"] = (i == 35) ? nil : i
  i += 1
end
si_dup = si.dup
p [:si_eq, si == si_dup, si == si, si.value?(box_val(nil)), si.value?(12), si.value?(999), si_dup["missing"]]
i = 0
while i < 36
  si.delete("k#{i}")
  i += 1
end
p [:si_sparse, si.keys, si.values, si.value?(box_val(nil)), si.dup == si, si.dup["missing"]]
si_r = { "a" => 1, "b" => 2 }
si_r.replace(si_r)
p [:si_self_replace, si_r.keys, si_r.values]
si_m = si_r.merge({ "b" => 20, "c" => 30 })
p [:si_merge, si_m.keys, si_m.values]

# Integer-to-String hash (dup, merge, self-replace, replace, eq, value?, keys, values, delete)
is = Hash.new("def")
i = 0
while i < 30
  is[i] = (i == 27) ? nil : "v#{i}"
  i += 1
end
is_dup = is.dup
p [:is_eq, is == is_dup, is == is, is.value?(nil), is.value?("v10"), is.value?("nope"), is_dup[999]]
i = 0
while i < 26
  is.delete(i)
  i += 1
end
p [:is_sparse, is.keys, is.values, is.dup == is, is.dup[999]]
is_r = { 1 => "x", 2 => "y" }
is_r.replace(is_r)
p [:is_self_replace, is_r.keys, is_r.values]
is_r.replace({ 3 => "z" })
p [:is_replace, is_r.keys, is_r.values]
is_m = is_r.merge({ 3 => "z2", 4 => "w" })
p [:is_merge, is_m.keys, is_m.values]

# String-to-String hash (dup, merge, self-replace, eq, value?, keys, values, delete)
ss = Hash.new("dflt")
i = 0
while i < 30
  ss["s#{i}"] = (i == 28) ? nil : "val#{i}"
  i += 1
end
ss_dup = ss.dup
p [:ss_eq, ss == ss_dup, ss == ss, ss.value?(nil), ss.value?("val5"), ss.value?("missing"), ss_dup["z"]]
i = 0
while i < 26
  ss.delete("s#{i}")
  i += 1
end
p [:ss_sparse, ss.keys, ss.values, ss.dup == ss, ss.dup["z"]]
ss_r = { "a" => "1", "b" => "2" }
ss_r.replace(ss_r)
p [:ss_self_replace, ss_r.keys, ss_r.values]
ss_m = ss_r.merge({ "b" => "22", "c" => "33" })
p [:ss_merge, ss_m.keys, ss_m.values]

# 2. Mixed-value hashes (String-keyed, Symbol-keyed, general-keyed)
strp = Hash.new("poly_def")
i = 0
while i < 25
  strp["p#{i}"] = (i % 2 == 0) ? i : "s#{i}"
  i += 1
end
strp_dup = strp.dup
p [:strp_eq, strp == strp_dup, strp == strp, strp.value?(4), strp.value?("s5"), strp.value?("nope"), strp_dup["x"]]
i = 0
while i < 22
  strp.delete("p#{i}")
  i += 1
end
p [:strp_sparse, strp.keys, strp.values, strp.dup == strp, strp.dup["x"]]
p [:strp_merge, strp.merge({ "p24" => "new", "z" => 1 }).keys, strp.merge({ "p24" => "new", "z" => 1 })["p24"]]

symp = Hash.new(123)
symp[:a] = 1
symp[:b] = "two"
symp[:c] = nil
symp_dup = symp.dup
p [:symp, symp == symp_dup, symp == symp, symp.keys, symp.values, symp.value?("two"), symp.value?(nil), symp_dup[:missing]]
symp_m = symp.merge({ c: 3, d: 4 })
p [:symp_merge, symp_m.keys, symp_m.values, symp_m[:missing]]

# NaN self-equality in a mixed-value hash (two NaNs computed apart compare
# by their bits, so a hash holding each is == here: docs/limitations.md)
nan1 = 0.0 / 0.0
hn1 = { a: nan1 }
hn2 = { a: nan1 }
p [:nan_eq, hn1 == hn1, hn1 == hn2]

# Custom #hash / #eql? key in general hash: dup must NOT call #hash; == calls #hash once per key
$hash_calls = 0
class KeyBox
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def hash
    $hash_calls += 1
    @v * 31 + 7
  end
  def eql?(other)
    other.is_a?(KeyBox) && @v == other.v
  end
end

pp1 = {}
pp2 = {}
i = 0
while i < 24
  pp1[KeyBox.new(i)] = i * 10
  pp2[KeyBox.new(i)] = i * 10
  i += 1
end
$hash_calls = 0
pp1_dup = pp1.dup
p [:pp_dup_hash_calls, $hash_calls, pp1_dup.length]
$hash_calls = 0
eq_res = (pp1 == pp2)
p [:pp_eq_hash_calls, eq_res, $hash_calls]

# Sparse general hash dup must also NOT call #hash
i = 0
while i < 20
  pp1.delete(KeyBox.new(i))
  i += 1
end
$hash_calls = 0
pp1_sp_dup = pp1.dup
p [:pp_sp_dup_hash_calls, $hash_calls, pp1_sp_dup.length, pp1_sp_dup[KeyBox.new(21)]]

# Cross-layout merge with default value and default proc
cross_a = box_val(Hash.new(888).merge({ "x" => 1, "y" => 2 }))
cross_b = box_val({ 10 => "ten", :s => true })
cross_m = cross_a.merge(cross_b)
p [:cross_merge, cross_m["x"], cross_m[10], cross_m[:s], cross_m["absent"]]

dp_a = box_val(Hash.new { |_h, k| "miss:#{k}" })
dp_a["a"] = 1
dp_m = dp_a.merge(box_val({ 2 => "two" }))
p [:cross_dproc, dp_m["a"], dp_m[2], dp_m["other"]]

# 3. OpenStruct get / dup / to_h / == / eql?
o1 = OpenStruct.new(a: 1, b: "hi", c: nil)
o2 = OpenStruct.new(b: "hi", a: 1, c: nil)
o3 = OpenStruct.new(a: 1.0, b: "hi", c: nil)
p [:ostruct_get, o1.a, o1.b, o1.c, o1.missing]
p [:ostruct_eq, o1 == o2, o1 == o1, o1 == o3, o1.eql?(o2), o1.eql?(o3)]
o_dup = o1.dup
o_dup.a = 99
p [:ostruct_dup, o1.a, o_dup.a, o1.to_h]

# 4. Dynamic ivars on Object.new and builtin containers
obj = Object.new
obj.instance_variable_set(:@x, 42)
obj.instance_variable_set(:@y, nil)
p [:obj_ivar, obj.instance_variable_get(:@x), obj.instance_variable_get(:@y), obj.instance_variable_get(:@z), obj.instance_variable_defined?(:@y), obj.instance_variable_defined?(:@z), obj.instance_variables]

arr = [1, 2]
arr.instance_variable_set(:@tag, "ok")
arr.instance_variable_set(:@empty, nil)
p [:bivar, arr.instance_variable_get(:@tag), arr.instance_variable_get(:@empty), arr.instance_variable_get(:@none), arr.instance_variable_defined?(:@empty), arr.instance_variables]

# 5. Named formatting lookup
p [:fmt_present, "%{a}-%{b}" % { a: "hi", b: nil }]
fmt_def = Hash.new("D")
fmt_def[:a] = "X"
p [:fmt_default, "%{a}-%{b}" % fmt_def]
fmt_pp = { "str" => 1, a: "ok", b: nil }
p [:fmt_pp, "%{a}-%{b}" % fmt_pp]
begin
  "%{a}-%{nope}" % { a: 1 }
rescue KeyError => e
  p [:fmt_keyerr, e.class.name, e.message]
end
fmt_str_def = Hash.new("S")
fmt_str_def["x"] = "1"
p [:fmt_str_def, "%{a}" % fmt_str_def]

# 6. **kwargs splats (valid, missing, unknown, mixed literal/splat, non-symbol)
def kw_fn(a:, b: 2, c: 3)
  [a, b, c]
end

def kw_fwd(h)
  kw_fn(**h)
end

def kw_mixed_before(h)
  kw_fn(z: 9, **h)
end

def kw_mixed_after(h)
  kw_fn(**h, y: 8)
end

def kw_mixed_both(h)
  kw_fn(x: 1, **h, y: 2)
end

p [:kw_valid, kw_fwd(box_val({ a: 10, c: 30 })), kw_fwd(box_val({ a: 10, b: 20, c: 30 }))]
p [:kw_missing, begin; kw_fwd(box_val({ b: 2 })); rescue ArgumentError => e; e.message; end]
p [:kw_unknown1, begin; kw_fwd(box_val({ a: 1, bad: 2 })); rescue ArgumentError => e; e.message; end]
p [:kw_unknown2, begin; kw_fwd(box_val({ a: 1, u1: 2, u2: 3 })); rescue ArgumentError => e; e.message; end]
p [:kw_before, begin; kw_mixed_before(box_val({ a: 1, u1: 2 })); rescue ArgumentError => e; e.message; end]
p [:kw_after, begin; kw_mixed_after(box_val({ a: 1, u1: 2 })); rescue ArgumentError => e; e.message; end]
p [:kw_overlap_after, begin; kw_mixed_after(box_val({ a: 1, y: 5, u1: 2 })); rescue ArgumentError => e; e.message; end]
p [:kw_both, begin; kw_mixed_both(box_val({ a: 1, y: 5, x: 6, u1: 2 })); rescue ArgumentError => e; e.message; end]
p [:kw_non_sym, begin; kw_fwd(box_val({ a: 1, "str" => 2 })); rescue ArgumentError => e; e.message; end]

# 7. Insertion-order short-circuiting on ==, eql?, and value? with raising callbacks
class BoomVal
  def ==(_other)
    raise "boom_eq"
  end
  def eql?(_other)
    raise "boom_eql"
  end
end

boom = BoomVal.new
sc_str1 = { "zzz" => 1, "aaa" => boom }
sc_str2 = { "zzz" => 2, "aaa" => boom }
p [:sc_str_eq, sc_str1 == sc_str2, sc_str1.value?(1)]
p [:sc_str_raise, begin; { "aaa" => boom, "zzz" => 1 } == { "aaa" => 2, "zzz" => 2 }; rescue RuntimeError => e; e.message; end]

sc_sym1 = { zzz: 1, aaa: boom }
sc_sym2 = { zzz: 2, aaa: boom }
p [:sc_sym_eq, sc_sym1 == sc_sym2, sc_sym1.value?(1)]
p [:sc_sym_raise, begin; { aaa: boom, zzz: 1 } == { aaa: 2, zzz: 2 }; rescue RuntimeError => e; e.message; end]

sc_os1 = OpenStruct.new(zzz: 1, aaa: boom)
sc_os2 = OpenStruct.new(zzz: 2, aaa: boom)
p [:sc_os_eq, sc_os1 == sc_os2, sc_os1.eql?(sc_os2)]
p [:sc_os_raise, begin; OpenStruct.new(aaa: boom, zzz: 1) == OpenStruct.new(aaa: 2, zzz: 2); rescue RuntimeError => e; e.message; end]

# 8. Cross-layout merge when #hash mutates the source hash (deletes later entry / clears)
class MutMergeKey
  attr_reader :id
  def initialize(id, mode = nil, target = nil, del_key = nil)
    @id = id
    @mode = mode
    @target = target
    @del_key = del_key
    @armed = false
  end
  def arm!
    @armed = true
  end
  def hash
    if @armed && @target
      @armed = false
      if @mode == :clear
        @target.clear
      else
        @target.delete(@del_key)
      end
    end
    @id * 37 + 11
  end
  def eql?(other)
    other.is_a?(MutMergeKey) && @id == other.id
  end
end

mk2 = MutMergeKey.new(2)
mk3 = MutMergeKey.new(3)
mb_last = {}
mk1_last = MutMergeKey.new(1, :del, mb_last, mk3)
mb_last[mk1_last] = :v1
mb_last[mk2] = :v2
mb_last[mk3] = :v3
mk1_last.arm!
mres_last = box_val({ "x" => 1 }).merge(box_val(mb_last))
p [:merge_mut_del_last, mres_last.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_last.values]

mb_mid = {}
mk1_mid = MutMergeKey.new(1, :del, mb_mid, mk2)
mb_mid[mk1_mid] = :v1
mb_mid[mk2] = :v2
mb_mid[mk3] = :v3
mk1_mid.arm!
mres_mid = box_val({ "x" => 1 }).merge(box_val(mb_mid))
p [:merge_mut_del_mid, mres_mid.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_mid.values]

mb_clr = {}
mk1_clr = MutMergeKey.new(1, :clear, mb_clr, nil)
mb_clr[mk1_clr] = :v1
mb_clr[mk2] = :v2
mb_clr[mk3] = :v3
mk1_clr.arm!
mres_clr = box_val({ "x" => 1 }).merge(box_val(mb_clr))
p [:merge_mut_clear, mres_clr.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_clr.values]

# Direct cross-layout merge (sp_poly_hash_merge) and block merge (sp_poly_hash_merge_blk)
mb_dir = {}
mk1_dir = MutMergeKey.new(1, :del, mb_dir, mk3)
mb_dir[mk1_dir] = :v1
mb_dir[mk2] = :v2
mb_dir[mk3] = :v3
mk1_dir.arm!
mres_dir = ({ "x" => 1 }).merge(mb_dir)
p [:merge_mut_direct, mres_dir.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_dir.values]

mb_blk = {}
mk1_blk = MutMergeKey.new(1, :del, mb_blk, mk3)
mb_blk[mk1_blk] = :v1
mb_blk[mk2] = :v2
mb_blk[mk3] = :v3
mblk = proc { |_k, _o, nv| nv }
mrecv_blk = box_val({ MutMergeKey.new(1) => :old })
mk1_blk.arm!
mres_blk = mrecv_blk.merge!(box_val(mb_blk), &mblk)
p [:merge_mut_blk, mres_blk.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_blk.values]

# Deleting current key or earlier key during #hash / merge! block / cross-layout ==
class MutSelfKey < MutMergeKey
  def hash
    if @armed && @target
      @armed = false
      @target.delete(self)
    end
    @id * 37 + 11
  end
end
mb_del_cur = {}
mk1_cur = MutSelfKey.new(1, :del, mb_del_cur, nil)
mb_del_cur[mk1_cur] = :v1
mb_del_cur[mk2] = :v2
mb_del_cur[mk3] = :v3
mk1_cur.arm!
mres_cur = box_val({ "x" => 1 }).merge(box_val(mb_del_cur))
p [:merge_mut_del_cur, mres_cur.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_cur.values]

mb_del_cur_dir = {}
mk1_cur_dir = MutSelfKey.new(1, :del, mb_del_cur_dir, nil)
mb_del_cur_dir[mk1_cur_dir] = :v1
mb_del_cur_dir[mk2] = :v2
mb_del_cur_dir[mk3] = :v3
mk1_cur_dir.arm!
mres_cur_dir = ({ "x" => 1 }).merge(mb_del_cur_dir)
p [:merge_mut_del_cur_dir, mres_cur_dir.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_cur_dir.values]

mb_del_prev = {}
mk1_prev = MutMergeKey.new(1)
mk2_prev = MutMergeKey.new(2, :del, mb_del_prev, mk1_prev)
mb_del_prev[mk1_prev] = :v1
mb_del_prev[mk2_prev] = :v2
mb_del_prev[mk3] = :v3
mk2_prev.arm!
mres_prev = box_val({ "x" => 1 }).merge(box_val(mb_del_prev))
p [:merge_mut_del_prev, mres_prev.keys.map { |k| k.is_a?(MutMergeKey) ? k.id : k }, mres_prev.values]

mb_blk_cur = { "a" => 10, "b" => 20, "c" => 30 }
mrecv_blk_cur = box_val({ "a" => 1 })
del_blk = proc { |k, _o, nv| mb_blk_cur.delete(k); nv }
mres_blk_cur = mrecv_blk_cur.merge!(box_val(mb_blk_cur), &del_blk)
p [:merge_mut_blk_del_cur, mres_blk_cur.keys, mres_blk_cur.values]

class MutEqVal
  def initialize(target, key)
    @target = target
    @key = key
  end
  def ==(_other)
    @target.delete(@key)
    true
  end
end
eq_a = {}
eq_a["a"] = MutEqVal.new(eq_a, "a")
eq_a["b"] = 1
eq_b = { "a" => 1, "b" => 2, 0 => 0 }
eq_b.delete(0)
p [:poly_eq_del_cur, box_val(eq_a) == box_val(eq_b)]

eq_ca = {}
eq_ca["a"] = MutEqVal.new(eq_ca, "a")
eq_ca["b"] = 1
eq_cb = { "a" => 1, "b" => 2 }
p [:cross_eq_del_cur, box_val(eq_ca) == box_val(eq_cb)]

# 9. keys/values across inline-capacity boundary (0, 1, 8, 9, 24)
[0, 1, 8, 9, 24].each do |cnt|
  hp = {}
  hs = {}
  i = 0
  while i < cnt
    hp[KeyBox.new(i)] = (i % 2 == 0) ? i : "v#{i}"
    hs["k#{i}"] = (i % 2 == 0) ? i : "s#{i}"
    i += 1
  end
  p [:kv_cnt, cnt, hp.keys.map(&:v), hp.values, hs.keys, hs.values]
end
hsym = { a: 1, b: "2", c: 3, d: "4", e: 5, f: "6", g: 7, h: "8", i: 9, j: "10" }
p [:kv_sym10, hsym.keys, hsym.values]

