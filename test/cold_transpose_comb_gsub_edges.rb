# Edge cases for Array#transpose, combinatorics (combination, permutation,
# repeated_combination, repeated_permutation), and String#gsub/#sub with Hash.

puts "=== transpose ==="
p [].transpose
p [[], []].transpose
p [[42]].transpose

# Rectangular Integer rows (including shifted rows)
r1 = [0, 1, 2, 3]; r1.shift
r2 = [9, 4, 5, 6]; r2.shift
p [r1, r2].transpose

# Integer rows with nil
in1 = [1, 2, 3]; in1[1] = nil
in2 = [4, 5, 6]; in2[2] = nil
p [in1, in2].transpose

# Rectangular Float rows (including shifted rows and nil)
f1 = [0.0, 1.5, 2.5]; f1.shift
f2 = [9.0, 3.5, 4.5]; f2.shift
p [f1, f2].transpose
fn1 = [1.5, 2.5]; fn1[0] = nil
fn2 = [3.5, 4.5]; fn2[1] = nil
p [fn1, fn2].transpose

# String rows (including nil, UTF-8, binary, empty strings, >8 rows)
sn1 = ["a", "b", "c"]; sn1[1] = nil
sn2 = ["d", "é", ""]
sn3 = ["x".b, "\xff".b, nil]
ts = [sn1, sn2, sn3].transpose
p ts.map { |col| col.map { |s| s.nil? ? nil : [s.encoding.name, s.bytes] } }

# >8 string rows (exceeds inline storage)
s10 = Array.new(10) { |i| ["r#{i}a", "r#{i}b"] }
p s10.transpose

# Homogeneous mixed-element rows
pm = [[1, "a", nil], [:x, 2.5, [3]]]
p pm.transpose

# Mixed row kinds (Integer, Float, String, Symbol, mixed, nested)
mr = [[1, 2], [3.5, 4.5], ["a", "b"], [:s, :t], [nil, true], [[10], [20]]]
p mr.transpose

# Large row count (>256 rows) across all four homogeneous row kinds
big_i = Array.new(270) { |r| [r, r + 1, r + 2] }.transpose
p [big_i.length, big_i[0].length, big_i[0][0], big_i[0][269], big_i[2][269]]
big_f = Array.new(270) { |r| [r * 0.5, r * 1.5] }.transpose
p [big_f.length, big_f[0].length, big_f[0][269], big_f[1][269]]
big_s = Array.new(270) { |r| ["a#{r}", "b#{r}"] }.transpose
p [big_s.length, big_s[0].length, big_s[0][0], big_s[1][269]]
big_p = Array.new(270) { |r| [r, "p#{r}"] }.transpose
p [big_p.length, big_p[0].length, big_p[0][269], big_p[1][269]]

# Error cases: ragged rows and non-array rows
begin
  [[1, 2], [3]].transpose
rescue IndexError => e
  p [e.class.name, e.message]
end
[[1, 2], 3, nil, "x", :sym].each_with_index do |bad, idx|
  next if idx == 0
  begin
    [[1, 2], bad].transpose
  rescue TypeError => e
    p [e.class.name, e.message]
  end
end

puts "=== combinatorics ==="
# Edge k values on empty and non-empty Integer and mixed Arrays
int_empty = [].map { |x| x + 0 }
int3 = [10, 1, 2, 3]; int3.shift
int3_nil = [1, 2, 3]; int3_nil[1] = nil
poly_empty = [].map { |x| x }
poly3 = [1, "b", :c]

[[-1, 0, 1, 2, 3, 4]].each do |ks|
  ks.each do |k|
    p [:ic, k, int3.combination(k).to_a]
    p [:ip, k, int3.permutation(k).to_a]
    p [:inc, k, int3_nil.combination(k).to_a]
    p [:inp, k, int3_nil.permutation(k).to_a]
    p [:pc, k, poly3.combination(k).to_a]
    p [:pp, k, poly3.permutation(k).to_a]
  end
end

[-1, 0, 1, 2].each do |k|
  p [:iec, k, int_empty.combination(k).to_a]
  p [:iep, k, int_empty.permutation(k).to_a]
  p [:ierc, k, int_empty.repeated_combination(k).to_a]
  p [:ierp, k, int_empty.repeated_permutation(k).to_a]
  p [:pec, k, poly_empty.combination(k).to_a]
  p [:pep, k, poly_empty.permutation(k).to_a]
  p [:perc, k, poly_empty.repeated_combination(k).to_a]
  p [:perp, k, poly_empty.repeated_permutation(k).to_a]
end

[-1, 0, 1, 2].each do |k|
  p [:irc, k, int3.repeated_combination(k).to_a]
  p [:irp, k, int3.repeated_permutation(k).to_a]
  p [:inrc, k, int3_nil.repeated_combination(k).to_a]
  p [:inrp, k, int3_nil.repeated_permutation(k).to_a]
  p [:prc, k, poly3.repeated_combination(k).to_a]
  p [:prp, k, poly3.repeated_permutation(k).to_a]
end

# Large n > 256 (exercises heap used-flags fallback for permutation)
big_int = (1..260).to_a
p [:big_ic1, big_int.combination(1).to_a.length, big_int.combination(1).to_a.last]
p [:big_ip1, big_int.permutation(1).to_a.length, big_int.permutation(1).to_a.last]
p [:big_ic260, big_int.combination(260).to_a.length, big_int.combination(260).to_a[0].last]

big_poly = (1..260).map { |i| i == 260 ? "end" : i }
p [:big_pc1, big_poly.combination(1).to_a.length, big_poly.combination(1).to_a.last]
p [:big_pp1, big_poly.permutation(1).to_a.length, big_poly.permutation(1).to_a.last]
p [:big_pc260, big_poly.combination(260).to_a.length, big_poly.combination(260).to_a[0].last]

# Large k > 64 (exercises heap accumulator fallback)
int70 = (1..70).to_a
p [:k70_ic, int70.combination(70).to_a.length, int70.combination(70).to_a[0].length]
p [:k70_irc, [7].repeated_combination(70).to_a.length, [7].repeated_combination(70).to_a[0].length]
p [:k70_irp, [7].repeated_permutation(70).to_a.length, [7].repeated_permutation(70).to_a[0].length]
poly70 = (1..70).map { |i| i == 70 ? "x" : i }
p [:k70_pc, poly70.combination(70).to_a.length, poly70.combination(70).to_a[0].last]
p [:k70_prc, ["z"].repeated_combination(70).to_a.length, ["z"].repeated_combination(70).to_a[0].last]
p [:k70_prp, ["z"].repeated_permutation(70).to_a.length, ["z"].repeated_permutation(70).to_a[0].last]

puts "=== gsub / sub with hash ==="
# Plain string-to-string hash, misses, default value, nil value overriding default
h_str = Hash.new("?")
h_str["a"] = "A"
h_str["b"] = nil
p "abcd".gsub(/[a-c]/, h_str)
p "abcd".sub(/[a-c]/, h_str)
p "zzzz".gsub(/[a-c]/, h_str)
p $~
p "ab".gsub(/(a)/, { "a" => "X" })
p [$~[0], $~[1]]

# Embedded NUL in key and value
p "a\0b\0c".gsub(/.\0/, { "a\0" => "X\0", "b\0" => "Y" }).bytes
p "a\0b".sub(/.\0/, { "a\0" => "Z\0" }).bytes

# Zero-width match
p "ab".gsub(//, { "" => "-" })

# Mixed-type hash: non-string values, default value, nil value, empty hash
class CustomRep
  def initialize(label)
    @label = label
  end
  def to_s
    @label
  end
end

h_poly = Hash.new(99)
h_poly["a"] = 123
h_poly["b"] = :sym
h_poly["c"] = nil
h_poly["d"] = CustomRep.new("OBJ")
h_poly[1] = "intkey"
p "abcde".gsub(/[a-e]/, h_poly)
p "abcde".sub(/[a-e]/, h_poly)
p "abc".gsub(/[a-c]/, { 1 => "x", "z" => 2 })

# default_proc capturing and storing the lookup key
captured = []
h_dp = Hash.new do |h, k|
  captured << k
  h[k] = "[#{k.upcase}]"
end
h_dp[1] = "ignore"
p "abac".gsub(/[a-c]/, h_dp)
p captured
p h_dp["a"], h_dp["b"], h_dp["c"]

# Custom object key with #eql? storing the lookup key: String#eql? must NOT call it
$weird_seen = []
class WeirdKey
  def hash
    "a".hash
  end
  def eql?(other)
    $weird_seen << other
    true
  end
end
h_weird = { WeirdKey.new => "NOPE", "z" => 2 }
p ["weird_gsub", "a".gsub(/a/, h_weird), $weird_seen]
p ["weird_sub", "a".sub(/a/, h_weird), $weird_seen]

# Binary / UTF-8 mixed replacements and Encoding::CompatibilityError
r_bin1 = "a-b-c".gsub(/-/, { "-" => "\xff".b, 1 => 2 })
p [r_bin1.encoding.name, r_bin1.bytes]
r_utf1 = "a-b-c".b.gsub(/-/, { "-" => "é", 1 => 2 })
p [r_utf1.encoding.name, r_utf1.bytes]
r_bin2 = "a-b".gsub(/-/, { "-" => "_".b, 1 => 2 })
p [r_bin2.encoding.name, r_bin2]
r_utf2 = "a-b".b.gsub(/-/, { "-" => "_", 1 => 2 })
p [r_utf2.encoding.name, r_utf2]

# Binary subject matching binary key
bin_subj = "\xffa\xff".b
p bin_subj.gsub(/\xff/n, { "\xff".b => "X", 1 => 2 })
p bin_subj.gsub(/\xff/n, { "\xff".b => "Y" })
# UTF-8 subject must not match binary non-ASCII key
p "é".gsub(/é/, { "é".b => "X", 1 => 2 })

# Encoding compatibility errors (both directions, prefix and suffix)
h_to_bin = { "a" => "\xff".b, 1 => 2 }
h_to_utf = { "a" => "é", 1 => 2 }
begin
  "éa".gsub(/a/, h_to_bin)
  puts "no error"
rescue Encoding::CompatibilityError => e
  p [e.class.name, e.message]
end
begin
  "aé".gsub(/a/, h_to_bin)
  puts "no error"
rescue Encoding::CompatibilityError => e
  p [e.class.name, e.message]
end
begin
  "\xffa".b.gsub(/a/, h_to_utf)
  puts "no error"
rescue Encoding::CompatibilityError => e
  p [e.class.name, e.message]
end
begin
  "a\xff".b.gsub(/a/, h_to_utf)
  puts "no error"
rescue Encoding::CompatibilityError => e
  p [e.class.name, e.message]
end
