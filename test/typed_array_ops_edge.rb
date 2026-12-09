# spinel: int64
# Edge cases for homogeneous and heterogeneous Array operations:
# - Float Array unshift, shift, delete_at(0), slice!(0, n), replace
# - String Array delete_at(0), slice!(0, n), insert, unshift, dup, shuffle
# - Object Array delete_at(0) and slice!(0, n) with GC
# - Float Array join (special floats, nil, encodings, NUL separator, large arrays)
# - String Array sort! / sort (sorted, reversed, duplicates, NULs, binary vs UTF-8)
# - String Array set operations (uniq, uniq!, &, |, -, intersect?)
# - Mixed Array slice assignment (all RHS array kinds, self-splice, past-end gaps, after shift)
# - Integer Range#step(k).to_a (inclusive/exclusive, pos/neg, near 64-bit bounds)
# - Integer and Float Array ==, <=>, include?, index, rindex, compact!, delete(nil)

def catch_err
  yield
  :ok
rescue => e
  e.class.name
end

# ---- 1. Float Array front operations (unshift, shift, delete_at(0), slice!(0, n), replace) ----
fa = [1.0]
fa.clear
500.times { |i| fa.unshift(i.to_f) }
p [fa.length, fa[0], fa[249], fa[499]]

# Interleaved unshift / shift / delete_at(0) / slice!(0, k) / push
fa2 = [1.0, 2.0, 3.0]
fa2.shift
fa2.unshift(10.5)
fa2.unshift(20.5)
p fa2
p fa2.delete_at(0)
p fa2.delete_at(-fa2.length)
p fa2
fa2.push(99.5)
p fa2.slice!(0, 2)
p fa2
p fa2.slice!(0, 100)
p fa2
# Rebuild after draining completely
fa2.unshift(7.5)
fa2.push(8.5)
fa2.unshift(6.5)
p fa2
fa2.replace([1.25, 2.25, 3.25])
p fa2

# Float Array frozen checks
faf = [1.0, 2.0, 3.0].freeze
p [
  catch_err { faf.unshift(0.0) },
  catch_err { faf.delete_at(0) },
  faf.delete_at(99),
  catch_err { faf.slice!(0, 1) },
  catch_err { faf.slice!(99, 1) }
]

# Float Array front operations with nil elements, compact!, then further unshifts
fan = [1.0, 2.0, 3.0, 4.0]
fan.shift
fan.unshift(nil)
fan.push(nil)
fan.unshift(9.0)
p fan
p fan.delete_at(0)
p fan.delete_at(0)
p fan.slice!(0, 2)
p fan
p fan.compact!
p fan
20.times { |i| fan.unshift(i.to_f) }
p [fan.length, fan[0], fan[-1]]

# ---- 2. String Array front operations, insert, dup, shuffle ----
# Short array (<= 4 elements) growing past small capacity after front removals
sa = ["a", "b", "c", "d"]
p sa.delete_at(0)
p sa.slice!(0, 2)
p sa
sa.unshift("x")
sa.unshift("y")
sa.unshift("z")
sa.push("w")
p sa

# Large array unshift, delete_at(0), slice!(0, n)
sa2 = ["init"]
sa2.clear
300.times { |i| sa2.unshift("v#{i}") }
p [sa2.length, sa2[0], sa2[150], sa2[299]]
removed_first = sa2.delete_at(0)
removed_slice = sa2.slice!(0, 50)
p [removed_first, removed_slice.length, removed_slice[0], removed_slice[-1], sa2.length, sa2[0]]

# String Array#insert (after shift, repeated front inserts, middle, end, past-end nil gap, negative, OOB)
sai = ["b", "c", "d"]
sai.shift
sai.insert(0, "a0")
sai.insert(0, "a1")
sai.insert(2, "mid")
sai.insert(-1, "end")
sai.insert(9, "far")
p sai
p catch_err { sai.insert(-100, "bad") }

# String Array frozen checks
saf = ["a", "b"].freeze
p [
  catch_err { saf.delete_at(0) },
  saf.delete_at(50),
  catch_err { saf.slice!(0, 1) },
  catch_err { saf.insert(0, "x") },
  catch_err { saf.unshift("x") }
]

# String Array dup & shuffle (short and long, with nil)
sa_small = ["p", "q"]
sa_small_d = sa_small.dup
sa_small_d[0] = "z"
p [sa_small, sa_small_d]
sa_big = Array.new(40) { |i| i == 5 ? nil : "s#{i}" }
sa_big_d = sa_big.dup
p [sa_big_d.length, sa_big_d[0], sa_big_d[5], sa_big_d[39]]
sa_shuf = sa_big.compact.shuffle
p [sa_shuf.length, sa_shuf.sort == sa_big.compact.sort]

# ---- 3. Object Array delete_at(0) & slice!(0, n) + GC ----
class Box
  attr_reader :v
  def initialize(v)
    @v = v
  end
end

# Homogeneous object array: delete_at(0) + push + shift + GC
pa_ptr_del = [Box.new(0)]
199.times { |i| pa_ptr_del.push(Box.new(i + 1)) }
p pa_ptr_del.delete_at(0).v
p pa_ptr_del.delete_at(-pa_ptr_del.length).v
50.times { pa_ptr_del.delete_at(0) }
100.times { |i| pa_ptr_del.push(Box.new(1000 + i)) }
GC.start
p [pa_ptr_del.length, pa_ptr_del[0].v, pa_ptr_del[-1].v]
while pa_ptr_del.length > 5
  pa_ptr_del.delete_at(0)
end
out_ptr_del = []
i = 0
while i < pa_ptr_del.length
  out_ptr_del.push(pa_ptr_del[i].v)
  i += 1
end
p out_ptr_del

# Object array with delete_at(0) + slice!(0, 50) + GC
pa_ptr = [Box.new(0)]
199.times { |i| pa_ptr.push(Box.new(i + 1)) }
p pa_ptr.delete_at(0).v
sl_ptr = pa_ptr.slice!(0, 50)
p [sl_ptr.length, sl_ptr[0].v, sl_ptr[-1].v, pa_ptr.length, pa_ptr[0].v]
100.times { |i| pa_ptr.push(Box.new(1000 + i)) }
GC.start
p [pa_ptr.length, pa_ptr[0].v, pa_ptr[-1].v]

# ---- 4. Float Array#join ----
fe = [1.0]
fe.clear
p [fe.join(","), fe.join(",").ascii_only?]
p [[1.5].join(","), [1.5].join("\xff".b).ascii_only?]
fn1 = [1.0]
fn1[0] = nil
p [fn1.join(","), fn1.join(",").bytesize]
fspec = [Float::NAN, Float::INFINITY, -Float::INFINITY, -0.0, 0.0, 1e20, 1e-5, 1e-4, 1e15, 1e16, 0.125]
p fspec.join(",")
fm = [1.0, nil, -0.0, nil, Float::INFINITY]
p fm.join("|")
# Encodings & embedded NUL separator
j_ascii = [1.0, 2.0].join(",")
j_utf8 = [1.0, 2.0].join("\u2014")
j_bin = [1.0, 2.0].join("\xff".b)
j_bin_ascii = [1.0, 2.0].join("a".b)
j_nul = [1.0, 2.0].join("\0")
p [j_ascii, j_ascii.ascii_only?]
p [j_utf8, j_utf8.encoding.name, j_utf8.length, j_utf8.bytesize]
p [j_bin.bytes, j_bin.encoding.name]
p [j_bin_ascii, j_bin_ascii.ascii_only?]
p [j_nul.bytes, j_nul.bytesize]
# Long separator + many elements
flong = Array.new(200) { |i| i * 0.25 }
jl = flong.join("-" * 20)
p [jl.bytesize, jl.start_with?("0.0--------------------0.25")]

# ---- 5. String Array#sort! / sort & set operations ----
s_empty = ["a"]; s_empty.clear
p s_empty.sort!
p ["only"].sort!
p ["b", "a"].sort!
p ["a", "b"].sort!

# Sorted, reverse-sorted, all-equal, many duplicates, random, sawtooth
s_sorted = Array.new(300) { |i| sprintf("k%04d", i) }
s_rev = s_sorted.reverse
s_eq = Array.new(300) { "same" }
s_dup = Array.new(300) { |i| "v#{(i * 7) % 5}" }
seed = 42
s_rand = Array.new(400) do
  seed = (seed * 1103515245 + 12345) & 0x7fffffff
  "#{(97 + (seed % 26)).chr}_#{seed % 1000}"
end
s_saw = Array.new(300) { |i| sprintf("p%04d", i < 150 ? i : 300 - i) }

p [s_sorted.dup.sort! == s_sorted, s_rev.dup.sort! == s_sorted]
p [s_eq.dup.sort! == s_eq, s_dup.dup.sort!.first, s_dup.dup.sort!.last]
s_rand_s = s_rand.dup.sort!
ok_rand = true
i = 1
while i < s_rand_s.length
  ok_rand = false if s_rand_s[i] < s_rand_s[i - 1]
  i += 1
end
p [ok_rand, s_rand_s.length, s_rand_s[0], s_rand_s[-1]]
s_saw_s = s_saw.dup.sort!
ok_saw = true
i = 1
while i < s_saw_s.length
  ok_saw = false if s_saw_s[i] < s_saw_s[i - 1]
  i += 1
end
p [ok_saw, s_saw_s[0], s_saw_s[-1]]

# Embedded NULs
s_nul = ["a\0b", "a\0a", "a", "a\0", "\0", ""]
p s_nul.sort.map { |x| x.bytes }

# Binary vs UTF-8 tie-breaker
u_e = "\xC3\xA9"
b_e = "\xC3\xA9".b
s_enc = [u_e, b_e, "abc", "abc".b, b_e, u_e]
s_enc_s = s_enc.sort
p s_enc_s.map { |x| [x.bytes, x.encoding.name] }

# Frozen String Array#sort!
p catch_err { ["b", "a"].freeze.sort! }
p catch_err { ["a"].freeze.sort! }

# String Array set operations on larger arrays (uniq, uniq!, &, |, -, intersect?)
ss_a = Array.new(40) { |i| i < 20 ? "prefix_#{i}" : "prefix_#{i - 20}_extra" }
ss_a << "prefix_0" << "prefix_1" << "a\0x" << "a\0y" << "a\0x"
ss_b = Array.new(25) { |i| "prefix_#{i * 2}" }
ss_b << "a\0x"
p [ss_a.uniq.length, (ss_a & ss_b).length, (ss_a | ss_b).length, (ss_a - ss_b).length, ss_a.intersect?(ss_b)]
ss_u = ss_a.dup
ss_u.uniq!
p [ss_u == ss_a.uniq, ss_u.include?("a\0x"), ss_u.include?("a\0y")]

# ---- 6. Mixed Array slice assignment ----
# Equal-length, shrinking, growing with mixed, Integer, Float, String, object, Symbol, scalar, nil, and empty RHS
pa = [1, "a", 2.5, :x, true]
pa[1, 2] = [10, 20]          # Integer Array equal
p pa
pa[1, 1] = [1.5, 2.5, 3.5]   # Float Array grow
p pa
pa[2, 3] = ["s1", "s2"]      # String Array shrink
p pa
pa[1, 1] = [:p, :q]          # Symbol Array grow
p pa
pa[0, 2] = [Box.new(7), Box.new(8)] # Object Array equal
p [pa[0].v, pa[1].v, pa.length]
pa[0, 2] = nil               # scalar nil
p pa
pa[0, 1] = []                # empty array delete
p pa
pa[1, 0] = 42                # scalar insert
p pa

# Integer and Float Arrays with nils spliced into a mixed Array
ia_nil = [1, nil, 3]
fa_nil = [1.5, nil, 3.5]
pa_n = ["x", "y"]
pa_n[1, 0] = ia_nil
pa_n[0, 1] = fa_nil
p pa_n

# Self-splice: middle, start, full, past-end
pa_self = [1, "a", 2]
pa_self[1, 1] = pa_self
p pa_self
pa_self2 = [1, "b"]
pa_self2[5, 0] = pa_self2
p pa_self2

# Gap fill past end
pa_gap = [1, "z"]
pa_gap[5, 0] = [9, "k"]
p pa_gap
pa_gap2 = [1, "z"]
pa_gap2[4, 2] = []
p pa_gap2

# Mixed Array slice assignment after shift on small and large arrays
pa_sh = [1, "a", 2, "b", 3, "c"]
pa_sh.shift
pa_sh.shift
pa_sh[1, 1] = [10, 20, 30, 40, 50, 60, 70, 80]
p pa_sh
pa_sh.shift
pa_sh[2, 3] = ["x"]
p pa_sh

# Mixed Array slice assignment errors & frozen
p [
  catch_err { [1, "a"].freeze[0, 1] = [2] },
  catch_err { a = [1, "a"]; a[0, -1] = [2] },
  catch_err { a = [1, "a"]; a[-10, 1] = [2] }
]

# Mixed Array slice assignment GC stress
pa_gc = [1, "start"]
150.times do |i|
  pa_gc[1, 0] = ["str_#{i}", i, Box.new(i)]
  pa_gc[1, 3] = ["rep_#{i}"] if i % 2 == 1
end
GC.start
p [pa_gc.length, pa_gc[0], pa_gc[-1]]

# ---- 7. Integer Range#step(k).to_a ----
p (1..10).step(3).to_a
p (1...10).step(3).to_a
p (1..10).step(1).to_a
p (1...10).step(1).to_a
p (1..1).step(1).to_a
p (1...1).step(1).to_a
p (10..1).step(1).to_a
p (10..1).step(-3).to_a
p (10...1).step(-3).to_a
p (10..10).step(-1).to_a
p (10...10).step(-1).to_a
p (-10..-1).step(3).to_a
p (-1..-10).step(-3).to_a
p (1..5).step(100).to_a
p (1...5).step(100).to_a
# Near 64-bit integer limits
imax = (1 << 62) - 1 + (1 << 62)
imin = -imax - 1
p ((imax - 5)..imax).step(2).to_a
p ((imax - 5)...imax).step(2).to_a
p (imin..(imin + 5)).step(2).to_a
p (imin...(imin + 5)).step(2).to_a
p (imax..(imax - 5)).step(-3).to_a
p (imin..(imin)).step(-1).to_a
p catch_err { (1..5).step(0).to_a }

# ---- 8. ==, <=>, include?, index, rindex, compact!, delete(nil), dup, shuffle ----
ia1 = [1, 2, 3, 4, 5]
ia2 = [1, 2, 3, 4, 5]
ia3 = [1, 2, 3, 4, 6]
ia1.shift; ia2.shift; ia3.shift # test after shifting front element
p [ia1 == ia1, ia1 == ia2, ia1 == ia3, ia1 <=> ia2, ia1 <=> ia3, ia3 <=> ia1]
p [ia1.include?(4), ia1.include?(99), ia1.index(4), ia1.rindex(4), ia1.index(99)]

# Integer Array with nils
ian1 = [1, nil, 3, nil, 1]
ian2 = [1, nil, 3, nil, 1]
ian3 = [1, 0, 3, nil, 1]
p [ian1 == ian2, ian1 == ian3, ian1 <=> ian2, ian1 <=> ian3]
p [ian1.include?(0), ian1.include?(1), ian1.index(0), ian1.index(1), ian1.rindex(1)]

# Integer Array compact! & delete(nil) (leading non-nil prefix, all nils, no nils, after shift)
ic = [10, 20, 30, nil, 40, nil, 50]
ic.shift
p [ic.compact!, ic]
p [ic.compact!, ic]
ic_all = [1, 2]
ic_all[0] = nil; ic_all[1] = nil
p [ic_all.compact!, ic_all]
ic_del = [5, 6, nil, 7, nil]
ic_del.delete(nil)
p ic_del
p catch_err { [1, 2].freeze.compact! }
p catch_err { [1, nil].freeze.compact! }
p catch_err { [1, nil].freeze.delete(nil) }
ic_f_nonil = [1, 2].freeze
p ic_f_nonil.delete(nil)

# Float Array ==, include?, index, rindex (0.0 vs -0.0, NaN identity vs distinct, nils)
fn = [0.0 / 0.0]
p [fn == fn, fn == [0.0 / 0.0]]
p [[-0.0, 1.5] == [0.0, 1.5], [0.0 / 0.0] == [0.0 / 0.0]]
p [[1.0, nil, -0.0] == [1.0, nil, 0.0], [1.0, nil] == [1.0, 0.0]]
fs = [1.5, -0.0, 2.5, 0.0, Float::NAN]
p [fs.include?(0.0), fs.include?(-0.0), fs.index(0.0), fs.rindex(-0.0), fs.include?(Float::NAN), fs.index(Float::NAN), fs.rindex(Float::NAN)]
fsn = [1.5, nil, 0.0, nil]
p [fsn.include?(0.0), fsn.index(0.0), fsn.rindex(0.0)]

# Float Array compact! & delete(nil) & dup & shuffle
fc = [1.5, 2.5, nil, 3.5, nil, 4.5]
p [fc.compact!, fc]
p [fc.compact!, fc]
fc_del = [1.0, nil, 2.0, nil]
fc_del.delete(nil)
p fc_del
p catch_err { [1.0, 2.0].freeze.compact! }
p catch_err { [1.0, nil].freeze.delete(nil) }
fc_dup = Array.new(30) { |i| i == 7 ? nil : i * 0.5 }
fc_dup2 = fc_dup.dup
p [fc_dup2.length, fc_dup2[0], fc_dup2[7], fc_dup2[29], fc_dup2 == fc_dup]
fc_sh = fc_dup.compact.shuffle
p [fc_sh.length, fc_sh.sort == fc_dup.compact.sort]
