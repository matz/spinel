# spinel: int64
# Edge cases for typed hash replace, merge, update, invert, inspect, to_a, keys, values, dup, and equality.

# ---- 1. Integer -> Integer hash ----
ii_a = {1 => 10, 2 => 20, 3 => 30}
ii_b = {2 => 200, 4 => 40, 5 => 50}

# replace: same/grow/shrink/empty/self
ii_dst = {9 => 90}
p ii_dst.replace(ii_a).equal?(ii_dst)
p [ii_dst, ii_dst.keys, ii_dst.values]

ii_large = {0 => 0}
i = 0
while i < 500
  ii_large[i] = i * 3
  i += 1
end
ii_dst.replace(ii_large)
p [ii_dst.length, ii_dst[0], ii_dst[250], ii_dst[499]]

# replace from sparse & ultra-sparse hash (after bulk deletes)
ii_sparse = {0 => 0}
i = 0
while i < 500
  ii_sparse[i] = i * 7
  i += 1
end
i = 0
while i < 490
  ii_sparse.delete(i)
  i += 1
end
ii_dst.replace(ii_sparse)
p [ii_dst.length, ii_dst.keys, ii_dst.values, ii_dst == ii_sparse, ii_sparse == ii_dst]
p [ii_sparse.dup == ii_dst, ii_sparse.dup.keys, ii_sparse.dup.values]

# replace with empty, empty with non-empty, self-replace
ii_empty = {0 => 0}
ii_empty.clear
ii_dst.replace(ii_empty)
p [ii_dst.length, ii_dst.keys, ii_dst.values, ii_dst.inspect]
ii_dst.replace(ii_a)
p [ii_dst.replace(ii_dst).equal?(ii_dst), ii_dst]

# replace defaults & bang transforms keeping receiver defaults
ii_d1 = Hash.new(42)
ii_d1[1] = 2
ii_d2 = Hash.new(99)
ii_d2[3] = 4
ii_d1.replace(ii_d2)
p [:ii_replace_def, ii_d1, ii_d1.default, ii_d1[999]]

ii_d3 = Hash.new(77)
ii_d3[1] = 10
ii_d3[2] = nil
ii_d3[3] = 30
ii_d3.compact!
p [:ii_compact_def, ii_d3, ii_d3.default, ii_d3[999]]

ii_d4 = Hash.new(55)
ii_d4[1] = 10
ii_d4[2] = 20
ii_d4[3] = 30
ii_d4.select! { |_k, v| v > 15 }
p [:ii_select_def, ii_d4, ii_d4.default, ii_d4[999]]

ii_copy = Hash[ii_d1]
p [:ii_hash_bracket, ii_copy, ii_copy.default]

# replace with nil values (dense, sparse, clearing nil values)
ii_nil = {1 => 10, 2 => nil, 3 => 30}
ii_nonil = {10 => 100, 20 => 200}
ii_t = {0 => 0}
ii_t.replace(ii_nil)
p [:ii_nil_rep, ii_t, ii_t[2], ii_t.key?(2), ii_t.values]
ii_t.replace(ii_nonil)
p [:ii_nonil_rep, ii_t, ii_t[10], ii_t.values]
ii_t.replace(ii_nil)
ii_t.replace(ii_empty)
p [:ii_nil_to_empty, ii_t, ii_t.length]

# sparse nil-bearing replace & dup & eq
ii_sp_nil = {0 => 0}
i = 0
while i < 300
  ii_sp_nil[i] = (i % 2 == 0) ? i : nil
  i += 1
end
i = 0
while i < 292
  ii_sp_nil.delete(i)
  i += 1
end
ii_sp_dst = {1 => 2}
ii_sp_dst.replace(ii_sp_nil)
p [:ii_sp_nil, ii_sp_dst, ii_sp_dst == ii_sp_nil, ii_sp_nil == ii_sp_dst, ii_sp_nil.dup == ii_sp_dst]

# merge & update: empty LHS, overlapping keys, nil values, default preservation
ii_def_empty = Hash.new(42)
ii_def_empty[1] = 1
ii_def_empty.clear
ii_def_rhs = Hash.new(99)
ii_def_rhs[3] = 30
ii_def_rhs[4] = 40
ii_m_empty = ii_def_empty.merge(ii_def_rhs)
p [:ii_merge_empty_lhs, ii_m_empty, ii_m_empty.default, ii_m_empty[999]]
p [:ii_merge_overlap, ii_a.merge(ii_b), ii_a.merge(ii_b).keys]
p [:ii_merge_self, ii_a.merge(ii_a)]
p [:ii_merge_empty_rhs, ii_a.merge(ii_empty)]

ii_m_nil1 = {1 => nil, 2 => 20, 3 => 30}
ii_m_nil2 = {1 => 10, 2 => nil, 4 => nil, 5 => 50}
p [:ii_merge_nils, ii_m_nil1.merge(ii_m_nil2), ii_m_nil1.merge(ii_m_nil2).keys, ii_m_nil1.merge(ii_m_nil2).values]

ii_u = {1 => 10, 2 => 20}
ii_u.update(ii_b)
p [:ii_update, ii_u, ii_u.keys]
ii_u_empty_def = Hash.new(42)
ii_u_empty_def[1] = 1
ii_u_empty_def.clear
ii_u_empty_def.update(ii_def_rhs)
p [:ii_update_empty_def, ii_u_empty_def, ii_u_empty_def.default, ii_u_empty_def[999]]
ii_u2 = {1 => 10}
ii_u2.merge!(ii_large)
p [:ii_merge_bang_large, ii_u2.length, ii_u2[0], ii_u2[1], ii_u2[499]]

# frozen checks
ii_frz = {1 => 2}.freeze
begin
  ii_frz.replace({3 => 4})
  puts "unexpected"
rescue FrozenError => e
  p [:ii_frz_rep, e.class.name]
end
begin
  ii_frz.replace(ii_frz)
  puts "unexpected"
rescue FrozenError => e
  p [:ii_frz_self_rep, e.class.name]
end
begin
  ii_frz.update({3 => 4})
  puts "unexpected"
rescue FrozenError => e
  p [:ii_frz_upd, e.class.name]
end
begin
  ii_frz.merge!({})
  puts "unexpected"
rescue FrozenError => e
  p [:ii_frz_mb_empty, e.class.name]
end

# inspect edge cases: empty, single, negative, zero, nil, >10 entries, 64-bit extremes
p [:ins_empty, ii_empty.inspect, ii_empty.inspect.frozen?]
p [:ins_single, {1 => 2}.inspect]
p [:ins_neg_zero_nil, {-5 => 0, 0 => -1, 42 => nil, -9223372036854775808 => 9223372036854775807}.inspect]

ii_big64 = {0 => 0}
ii_big64.clear
i = 0
while i < 20
  k = -1000000000000000000 - i
  v = 1000000000000000000 + i
  ii_big64[k] = (i == 10) ? nil : v
  i += 1
end
p [:ins_big64, ii_big64.inspect]

# ---- 2. String -> Integer hash ----
si_a = {"a" => 1, "b" => 2, "c" => 3}
si_b = {"b" => 20, "d" => 4}
si_empty = {"x" => 1}
si_empty.clear

si_dst = {"z" => 9}
si_dst.replace(si_a)
p [:si_rep, si_dst, si_dst.keys, si_dst.values]

si_large = {"k0" => 0}
i = 0
while i < 400
  si_large["k#{i}"] = i * 2
  i += 1
end
si_dst.replace(si_large)
p [:si_rep_large, si_dst.length, si_dst["k0"], si_dst["k399"]]

# sparse String->Integer
si_sparse = {"k0" => 0}
i = 0
while i < 400
  si_sparse["k#{i}"] = i
  i += 1
end
i = 0
while i < 394
  si_sparse.delete("k#{i}")
  i += 1
end
si_dst.replace(si_sparse)
p [:si_sparse, si_dst, si_dst == si_sparse, si_sparse == si_dst]

# String->Integer merge, empty LHS with default, nil values, to_a
si_def_e = Hash.new(11)
si_def_e["x"] = 1
si_def_e.clear
si_def_rhs = Hash.new(88)
si_def_rhs["b"] = 20
si_def_rhs["d"] = 4
si_m_e = si_def_e.merge(si_def_rhs)
p [:si_merge_empty_lhs, si_m_e, si_m_e.default, si_m_e["missing"]]
si_def_e.update(si_def_rhs)
p [:si_update_empty_def, si_def_e, si_def_e.default, si_def_e["missing"]]
p [:si_merge, si_a.merge(si_b), si_a.merge(si_b).keys]

si_nil = {"a" => nil, "b" => 2, "c" => nil}
si_nil2 = {"a" => 1, "b" => nil, "d" => 4}
p [:si_merge_nils, si_nil.merge(si_nil2), si_nil.to_a, si_nil.values]

# ---- 3. String -> String hash ----
ss_a = {"a" => "1", "b" => "2", "c" => "3"}
ss_b = {"b" => "20", "d" => "4"}
ss_empty = {"x" => "y"}
ss_empty.clear

ss_dst = {"z" => "9"}
ss_dst.replace(ss_a)
p [:ss_rep, ss_dst, ss_dst.keys, ss_dst.values, ss_dst.to_a]

ss_large = {"k0" => "v0"}
i = 0
while i < 400
  ss_large["k#{i}"] = "v#{i}"
  i += 1
end
ss_dst.replace(ss_large)
p [:ss_rep_large, ss_dst.length, ss_dst["k0"], ss_dst["k399"]]

# sparse String->String
ss_sparse = {"k0" => "v0"}
i = 0
while i < 400
  ss_sparse["k#{i}"] = "v#{i}"
  i += 1
end
i = 0
while i < 395
  ss_sparse.delete("k#{i}")
  i += 1
end
ss_dst.replace(ss_sparse)
p [:ss_sparse, ss_dst, ss_dst == ss_sparse, ss_sparse == ss_dst, ss_sparse.dup == ss_dst]

# merge & defaults
ss_def_e = Hash.new("fallback")
ss_def_e["x"] = "y"
ss_def_e.clear
ss_def_rhs = Hash.new("other")
ss_def_rhs["b"] = "20"
ss_def_rhs["d"] = "4"
ss_m_e = ss_def_e.merge(ss_def_rhs)
p [:ss_merge_empty_lhs, ss_m_e, ss_m_e.default, ss_m_e["missing"]]
ss_def_e.update(ss_def_rhs)
p [:ss_update_empty_def, ss_def_e, ss_def_e.default, ss_def_e["missing"]]
p [:ss_merge, ss_a.merge(ss_b), ss_a.merge(ss_b).keys]

# invert: empty, unique, duplicate values, large, mutable value isolation
p [:ss_inv_empty, ss_empty.invert]
p [:ss_inv_unique, ss_a.invert, ss_a.invert.keys]
ss_dupv = {"a" => "x", "b" => "y", "c" => "x", "d" => "z", "e" => "y"}
p [:ss_inv_dup, ss_dupv.invert, ss_dupv.invert.keys]

ss_inv_large = ss_large.invert
p [:ss_inv_large, ss_inv_large.length, ss_inv_large["v0"], ss_inv_large["v399"]]

mut_val = +"hello"
ss_mut = {"k" => mut_val}
ss_mut_inv = ss_mut.invert
mut_val << "!"
p [:ss_inv_mut, ss_mut_inv["hello"], ss_mut_inv["hello!"], ss_mut_inv.keys]

# ENV snapshot sanity (ensure non-ENV optimization never breaks ENV)
ENV["SPINEL_TYPED_HASH_TEST_VAR"] = "ok123"
p [:env_check, ENV["SPINEL_TYPED_HASH_TEST_VAR"]]
ENV.delete("SPINEL_TYPED_HASH_TEST_VAR")
p [:env_deleted, ENV["SPINEL_TYPED_HASH_TEST_VAR"]]

# ---- 4. Integer -> String hash ----
is_a = {1 => "one", 2 => "two", 3 => "three"}
is_b = {2 => "TWO", 4 => "four"}
is_empty = {0 => "z"}
is_empty.clear

is_dst = {9 => "nine"}
is_dst.replace(is_a)
p [:is_rep, is_dst, is_dst.keys, is_dst.values, is_dst.to_a]

is_sparse = {0 => "v0"}
i = 0
while i < 400
  is_sparse[i] = "v#{i}"
  i += 1
end
i = 0
while i < 395
  is_sparse.delete(i)
  i += 1
end
is_dst.replace(is_sparse)
p [:is_sparse, is_dst, is_dst.keys, is_dst.values, is_dst == is_sparse, is_sparse == is_dst]

is_def_e = Hash.new("none")
is_def_e[1] = "a"
is_def_e.clear
is_def_rhs = Hash.new("other")
is_def_rhs[2] = "TWO"
is_def_rhs[4] = "four"
is_m_e = is_def_e.merge(is_def_rhs)
p [:is_merge_empty_lhs, is_m_e, is_m_e.default, is_m_e[999]]
is_def_e.update(is_def_rhs)
p [:is_update_empty_def, is_def_e, is_def_e.default, is_def_e[999]]
p [:is_merge, is_a.merge(is_b), is_a.merge(is_b).keys, is_empty.keys, is_empty.values, is_empty.to_a]

# ---- 5. Overwrite-only & partial-overlap large merges, and sparse cleared-nil hashes ----
# Overwrite-only merge/update where combined length exceeds half capacity
ov_ii_a = {0 => 0}
ov_ii_b = {0 => 0}
ov_ss_a = {"k0" => "a0"}
ov_ss_b = {"k0" => "b0"}
i = 0
while i < 400
  ov_ii_a[i] = i
  ov_ii_b[i] = i * 10
  k = "k#{i}"
  ov_ss_a[k] = "a#{i}"
  ov_ss_b[k] = "b#{i}"
  i += 1
end
ov_ii_m = ov_ii_a.merge(ov_ii_b)
p [:ov_ii_merge, ov_ii_m.length, ov_ii_m[0], ov_ii_m[200], ov_ii_m[399], ov_ii_m == ov_ii_b]
ov_ss_m = ov_ss_a.merge(ov_ss_b)
p [:ov_ss_merge, ov_ss_m.length, ov_ss_m["k0"], ov_ss_m["k200"], ov_ss_m["k399"], ov_ss_m == ov_ss_b]

# Partially overlapping merge crossing load threshold mid-walk
ov_ii_part = {0 => 0}
ov_ss_part = {"k0" => "p0"}
i = 200
while i < 600
  ov_ii_part[i] = i * 100
  ov_ss_part["k#{i}"] = "p#{i}"
  i += 1
end
ov_ii_pm = ov_ii_a.merge(ov_ii_part)
p [:ov_ii_part, ov_ii_pm.length, ov_ii_pm[0], ov_ii_pm[199], ov_ii_pm[200], ov_ii_pm[599]]
ov_ss_pm = ov_ss_a.merge(ov_ss_part)
p [:ov_ss_part, ov_ss_pm.length, ov_ss_pm["k0"], ov_ss_pm["k199"], ov_ss_pm["k200"], ov_ss_pm["k599"]]

# Sparse hash whose nil values were all overwritten (retained nil storage, 0 live nils)
sp_cln_ii = {0 => nil}
i = 0
while i < 500
  sp_cln_ii[i] = (i % 3 == 0) ? nil : i
  i += 1
end
i = 0
while i < 495
  sp_cln_ii.delete(i)
  i += 1
end
# Overwrite all remaining nil values with non-nil integers
i = 495
while i < 500
  sp_cln_ii[i] = i * 2
  i += 1
end
sp_cln_rep = {1 => nil, 2 => 2}
sp_cln_rep.replace(sp_cln_ii)
p [:sp_cln_ii_rep, sp_cln_rep, sp_cln_rep.values, sp_cln_rep == sp_cln_ii, sp_cln_ii.dup == sp_cln_rep]
sp_cln_m = {1 => 10, 496 => nil}.merge(sp_cln_ii)
p [:sp_cln_ii_merge, sp_cln_m, sp_cln_m.values]

# Same for String -> Integer sparse hash with cleared nils and one kept nil
sp_cln_si = {"k0" => nil}
i = 0
while i < 500
  sp_cln_si["k#{i}"] = (i % 2 == 0) ? nil : i
  i += 1
end
i = 0
while i < 496
  sp_cln_si.delete("k#{i}")
  i += 1
end
sp_cln_si["k496"] = 496
sp_cln_si["k498"] = 498
sp_cln_si_rep = {"z" => nil}
sp_cln_si_rep.replace(sp_cln_si)
p [:sp_cln_si_rep, sp_cln_si_rep, sp_cln_si_rep.values, sp_cln_si_rep == sp_cln_si]
sp_cln_si["k499"] = nil
sp_cln_si_rep2 = {"z" => 1}
sp_cln_si_rep2.replace(sp_cln_si)
sp_cln_si_m2 = {"k499" => 999, "keep" => 1}.merge(sp_cln_si)
p [:sp_cln_si_live_nil, sp_cln_si_rep2, sp_cln_si_rep2.values, sp_cln_si_m2, sp_cln_si_m2.values]

# Same-capacity sparse nil-bearing replace (receiver with and without nil values)
sp_two_nil = {0 => nil}
i = 0
while i < 200
  sp_two_nil[i] = nil
  i += 1
end
i = 0
while i < 198
  sp_two_nil.delete(i)
  i += 1
end
sp_same_with_nil = {1 => nil, 2 => 2}
sp_same_with_nil.replace(sp_two_nil)
sp_same_no_nil = {1 => 10, 2 => 20}
sp_same_no_nil.replace(sp_two_nil)
p [:sp_same_cap_nil, sp_same_with_nil, sp_same_with_nil.keys, sp_same_with_nil.values,
   sp_same_no_nil, sp_same_no_nil.keys, sp_same_no_nil.values]
