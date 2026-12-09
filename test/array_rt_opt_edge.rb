# frozen_string_literal: true

# 1. Integer Array#unshift + delete_at(0) (with and without nils)
ia = [0]
ia.pop
200.times { |i| ia.unshift(i) }
p ia.length, ia.first, ia[100], ia.last
p ia.delete_at(0), ia.delete_at(0), ia.delete_at(50), ia.delete_at(-1), ia.length
10.times { |i| ia.unshift(-i - 1) }
p ia[0, 12]

nia = [1, nil]
nia.clear
140.times do |i|
  if i % 3 == 0
    nia.unshift(nil)
  else
    nia.unshift(i)
  end
end
p nia.length, nia.count(nil), nia.include?(nil), nia.compact.length
p nia.delete_at(0), nia.delete_at(0), nia.delete_at(0), nia.delete_at(64), nia.delete_at(-1)
p nia.length, nia.count(nil), nia[0, 6], nia[-4, 4]
p nia.slice!(0, 5), nia.slice!(60, 5), nia.slice!(120, 1_000_000_000).length, nia.length

# 2. Float Array set operations (-0.0, +0.0, NaN, Inf, nils, large > 16)
neg0 = -0.0
pos0 = 0.0
f_small = [neg0, pos0, 1.5, 1.5]
fu_small = f_small.uniq
p fu_small.length, (1.0 / fu_small[0]) < 0

fa_big = [neg0]
25.times { |i| fa_big.push((i % 10).to_f) }
fa_big.push(pos0)
fa_big.push(Float::INFINITY)
fa_big.push(-Float::INFINITY)
fa_big.push(Float::INFINITY)
fu_big = fa_big.uniq
p fu_big.length, (1.0 / fu_big[0]) < 0, fu_big[-2], fu_big[-1]

fa_dup = fa_big.dup
fa_dup.uniq!
p fa_dup.length, (1.0 / fa_dup[0]) < 0

fb_big = [pos0]
25.times { |i| fb_big.push(((i % 10) + 5).to_f) }
fb_big.push(-Float::INFINITY)
fi_big = fa_big & fb_big
p fi_big.length, (1.0 / fi_big[0]) < 0, fi_big
p (fa_big | fb_big).length, (fa_big - fb_big).length
p fa_big.intersect?(fb_big)

# Smaller-side intersect? (asymmetric sizes, hit and miss)
f_tiny = Array.new(25) { |i| i.to_f }
f_huge_miss = Array.new(200) { |i| (i + 1000).to_f }
f_huge_hit = Array.new(200) { |i| (i + 1000).to_f }
f_huge_hit[199] = 24.0
p f_tiny.intersect?(f_huge_miss), f_huge_miss.intersect?(f_tiny)
p f_tiny.intersect?(f_huge_hit), f_huge_hit.intersect?(f_tiny)

# NaN handling in Float Array set operations (> 16 elements)
nan = Float::NAN
fn1 = Array.new(20) { |i| (i % 5).to_f }
fn1.push(nan)
fn1.push(nan)
fn2 = Array.new(20) { |i| ((i % 5) + 3).to_f }
fn2.push(nan)
p fn1.uniq.length, fn1.uniq.last.nan?
p (fn1 & fn2).length, (fn1 & fn2).last.nan?
p fn1.intersect?(fn2)
p (fn1 - fn2).map { |x| x.nan? ? "NaN" : x }
p (fn1 | fn2).length

# Nil-bearing Float Array set operations (> 16 elements, 0.0 vs nil)
nfa = Array.new(25) { |i| i % 4 == 0 ? nil : (i % 6).to_f }
nfb = Array.new(25) { |i| i % 5 == 0 ? nil : ((i % 6) + 2).to_f }
p nfa.uniq
nfa_u = nfa.dup
nfa_u.uniq!
p nfa_u
p nfa & nfb
p nfa | nfb
p nfa - nfb
p nfa.intersect?(nfb)
nfa_no_nil = Array.new(20) { |i| (i % 5).to_f }
nfa_no_nil[0] = nil
nfa_no_nil[0] = 0.0
nfa_no_nil.uniq!
p nfa_no_nil, nfa_no_nil.include?(nil)

# 3. Nil-bearing Integer Array set operations (> 16 elements, 0 vs nil)
ina = Array.new(25) { |i| i % 4 == 0 ? nil : (i % 6) }
inb = Array.new(25) { |i| i % 5 == 0 ? nil : ((i % 6) + 2) }
in_only_zero = Array.new(20) { |i| i == 0 ? 0 : i + 100 }
in_only_nil = Array.new(20) { |i| i == 0 ? nil : i + 200 }
p ina.uniq
ina_u = ina.dup
ina_u.uniq!
p ina_u
p ina & inb
p ina | inb
p ina - inb
p ina.intersect?(inb)
p in_only_zero.intersect?(in_only_nil), (in_only_zero & in_only_nil)
p in_only_zero - in_only_nil, in_only_nil - in_only_zero

# 4. String Array set operations (> 16 elements, nil vs "")
sa = Array.new(25) { |i| i % 5 == 0 ? nil : (i % 4 == 0 ? "" : "s#{i % 7}") }
sb = Array.new(25) { |i| i % 6 == 0 ? nil : "s#{(i % 7) + 2}" }
p sa.uniq
sa_u = sa.dup
sa_u.uniq!
p sa_u
p sa & sb
p sa | sb
p sa - sb
p sa.intersect?(sb)
s_small = Array.new(20) { |i| "k#{i}" }
s_large = Array.new(100) { |i| "z#{i}" }
p s_small.intersect?(s_large), s_large.intersect?(s_small)
s_large[99] = "k19"
p s_small.intersect?(s_large), s_large.intersect?(s_small)

# 5. Integer / Float / String Array#join (long sep > 256 B, embedded NUL, nils, negatives)
long_sep = ("AB" * 200)
ij = [-2147483647 - 1, -1, 0, nil, 42, 2147483647]
p ij.join(","), ij.join(""), ij.join(long_sep).bytesize
p ([] + [1])[0, 0].join(",")
fj = [1.5, nil, -0.0, 2.25]
p fj.join(","), fj.join(long_sep).bytesize
sj = ["a\x00b", nil, "c\x00d", ""]
s_nul_sep = "\x00|"
sj_res = sj.join(s_nul_sep)
p sj_res.bytesize, sj_res.bytes
p sj.join(long_sep).bytesize
sj_bin = ["hi", "\xff".b]
p sj_bin.join("-").encoding.name, sj_bin.join("-").bytes

# 6. Mid-array and self-aliasing splices (Integer, Float, and String Arrays)
# Shifted Integer Array with nil elements
si = [10, 20, 30, nil, 50, 60]
si.shift
si[1, 2] = [100, 200, 300, 400]
p si
si[2, 3] = [9]
p si
si[1, 1] = si
p si
si[3, 1_000_000_000] = [7, 8]
p si

# Plain Integer Array (no nil bitmap) self-splice growing and shrinking with remaining tail
pi = [1, 2, 3, 4, 5]
pi[1, 1] = pi
p pi
pi_s = [10, 20, 30, 40, 50, 60]
pi_s.shift
pi_s[1, 2] = pi_s
p pi_s
pi_shrink = [1, 2, 3, 4, 5, 6]
pi_shrink[1, 4] = [99]
p pi_shrink
pi_self_tail = [1, 2, 3]
pi_self_tail[1, 0] = pi_self_tail
p pi_self_tail
pi_self_shr = [10, 20, 30, 40, 50]
pi_self_shr[1, 3] = pi_self_shr[0, 1]
p pi_self_shr
pi_self_mid = [1, 2, 3, 4]
pi_self_mid[1, 2] = pi_self_mid
p pi_self_mid

# Shifted Float Array with nil elements
sf = [1.0, 2.0, 3.0, nil, 5.0]
sf.shift
sf[1, 1] = [9.5, 8.5, 7.5]
p sf
sf[1, 2] = sf
p sf
sf[2, 1_000_000_000] = [0.5]
p sf

# Plain Float Array (no nil bitmap) self-splice growing and shrinking with remaining tail
pf = [1.5, 2.5, 3.5, 4.5]
pf[1, 1] = pf
p pf
pf_tail = [1.0, 2.0, 3.0]
pf_tail[1, 0] = pf_tail
p pf_tail
pf_shr = [1.0, 2.0, 3.0, 4.0, 5.0]
pf_shr[1, 3] = [9.0]
p pf_shr
pf_mid = [1.0, 2.0, 3.0, 4.0]
pf_mid[1, 2] = pf_mid
p pf_mid

# Shifted String Array growing past small size, self-aliasing, equal-length with fresh strings
ss = [+"a", +"b", +"c"]
ss.shift
ss[0, 1] = [+"x", +"y", +"z", +"w"]
p ss
ss[1, 2] = [+"p" + "q", +"r" + "s"]
p ss
ss[1, 1] = ss
p ss
ss[2, 1_000_000_000] = [+"end"]
p ss

# 7. compact, concat (+), product, Float step
c_int = Array.new(130) { |i| i % 7 == 0 ? nil : i }
p c_int.compact.length, c_int.compact.first, c_int.compact.last
c_int_clean = [1, 2, 3, 4]
p c_int_clean.compact, c_int_clean + [5, 6]
c_flt = Array.new(130) { |i| i % 7 == 0 ? nil : i.to_f }
p c_flt.compact.length, (c_flt + [99.5]).length
c_str = [+"a", nil, +"b", nil, +"c"]
p c_str.compact, c_str + [+"d"]
p [1, nil, 3].product([10, nil])
p (0.0..2.0).step(0.5).to_a

# 8. Live String enumerators (size without materializing + live mutation + to_a)
ms = +"ab\u00e9"
ec = ms.each_char
eb = ms.each_byte
ecp = ms.each_codepoint
esl = ms.each_char.each_slice(2)
eco = ms.each_char.each_cons(2)
ewi = ms.each_byte.with_index(10)
enest = ms.each_char.each_slice(2).with_index(1)
p ec.size, eb.size, ecp.size, esl.size, eco.size, ewi.size, enest.size
ms << "d\u00f1"
p ec.size, eb.size, ecp.size, esl.size, eco.size, ewi.size, enest.size
p ec.to_a, eb.to_a, ecp.to_a, esl.to_a, eco.to_a, ewi.to_a, enest.to_a

# Binary string with embedded NUL
mb = +"a\x00\xff".b
p mb.each_char.size, mb.each_byte.size, mb.each_codepoint.size
p mb.each_char.each_slice(2).size, mb.each_char.each_cons(4).size
p mb.each_char.to_a.map(&:bytes), mb.each_codepoint.to_a

# Invalid UTF-8: each_codepoint.size succeeds without raising, to_a raises ArgumentError
bad = +"\xffa"
bad_cp = bad.each_codepoint
p bad_cp.size, bad.each_char.size
begin
  bad_cp.to_a
  puts "NO_RAISE"
rescue ArgumentError => e
  puts "RAISED: #{e.message}"
end

# Empty string enumerators
emp = +""
p emp.each_char.size, emp.each_char.each_slice(3).size, emp.each_char.each_cons(3).size, emp.each_byte.with_index.size
p emp.each_char.to_a, emp.each_char.each_slice(3).to_a, emp.each_char.each_cons(3).to_a

# 9. intersect? index-0 early-hit cases (plain/nil Int, plain/nil/NaN/-0.0 Float, String)
ie0_a = Array.new(200) { |i| i == 0 ? 777 : i + 1000 }
ie0_b = Array.new(200) { |i| i == 0 ? 777 : i + 2000 }
p [:int_e0_hit, ie0_a.intersect?(ie0_b)]
ie0_na = Array.new(200) { |i| i == 0 ? nil : i + 1000 }
ie0_nb = Array.new(200) { |i| i == 0 ? nil : i + 2000 }
ie0_zb = Array.new(200) { |i| i == 0 ? 0 : i + 2000 }
p [:int_e0_nil, ie0_na.intersect?(ie0_nb), ie0_na.intersect?(ie0_zb), ie0_zb.intersect?(ie0_na)]

fe0_a = Array.new(200) { |i| i == 0 ? 1.5 : (i + 1000).to_f }
fe0_b = Array.new(200) { |i| i == 0 ? 1.5 : (i + 2000).to_f }
fe0_mz = Array.new(200) { |i| i == 0 ? -0.0 : (i + 1000).to_f }
fe0_pz = Array.new(200) { |i| i == 0 ? 0.0 : (i + 2000).to_f }
p [:flt_e0_hit, fe0_a.intersect?(fe0_b), fe0_mz.intersect?(fe0_pz)]
fe0_na = Array.new(200) { |i| i == 0 ? nil : (i + 1000).to_f }
fe0_nb = Array.new(200) { |i| i == 0 ? nil : (i + 2000).to_f }
p [:flt_e0_nil, fe0_na.intersect?(fe0_nb), fe0_na.intersect?(fe0_pz), fe0_pz.intersect?(fe0_na)]

fe0_nan_a = Array.new(200) { |i| i == 0 ? Float::NAN : (i + 1000).to_f }
fe0_nan_b = Array.new(200) { |i| i == 0 ? Float::NAN : (i + 2000).to_f }
p [:flt_e0_nan, fe0_nan_a.intersect?(fe0_b), fe0_nan_a.intersect?(fe0_nb), fe0_nan_a.intersect?(fe0_nan_b)]

se0_a = Array.new(200) { |i| i == 0 ? "hit" : "a#{i}" }
se0_b = Array.new(200) { |i| i == 0 ? +"hit" : "b#{i}" }
p [:str_e0_hit, se0_a.intersect?(se0_b)]
