# spinel: int64
# Edge-case coverage for Integer.sqrt, Integer#gcd/lcm, Digest SHA-1/384/512,
# sprintf/format/String#%, and Kernel#Rational(String).

require "digest"

# --- 1. Integer.sqrt ---
sqrt_small_ok = true
(0..100).each do |n|
  r = Integer.sqrt(n)
  unless r * r <= n && (r + 1) * (r + 1) > n
    sqrt_small_ok = false
    puts "BAD sqrt(#{n}) = #{r}"
  end
end
puts "sqrt_0_100=#{sqrt_small_ok}"

big_sq_root = 3_037_000_499
big_sq = big_sq_root * big_sq_root
p26_plus1 = (1 << 26) + 1
sqrt_edges = [
  (1 << 31) - 1, 1 << 31, (1 << 31) + 1,
  (1 << 52) - 1, 1 << 52, (1 << 52) + 1,
  p26_plus1 * p26_plus1 - 1, p26_plus1 * p26_plus1,
  (1 << 53) - 1, 1 << 53, (1 << 53) + 1,
  big_sq - 1, big_sq, big_sq + 1,
  (1 << 62) - 1,
  9_223_372_036_854_775_807
]
sqrt_edges.each do |n|
  puts "sqrt(#{n})=#{Integer.sqrt(n)}"
end

[-1, -2, -1_000_000].each do |n|
  begin
    Integer.sqrt(n)
    puts "sqrt_neg_missed=#{n}"
  rescue Math::DomainError => e
    puts "sqrt_neg=#{e.class}:#{e.message}"
  end
end

# --- 2. Integer#gcd and Integer#lcm ---
gcd_pairs = [
  [0, 0], [0, 42], [42, 0], [0, -17], [-17, 0],
  [1, 1], [-12, 18], [12, -18], [-12, -18],
  [1071, 462], [17, 31],
  [1 << 20, 1 << 15], [1 << 40, 3 * (1 << 35)],
  [1_134_903_170, 701_408_733],
  [(1 << 62) - 1, (1 << 31) - 1],
  [(1 << 62) - 1, (1 << 62) - 2]
]
gcd_pairs.each do |a, b|
  puts "gcd(#{a},#{b})=#{a.gcd(b)}"
end

# Exercise polymorphic receiver/argument dispatch as well
poly_nums = [0, -24, 36, 1_134_903_170, 701_408_733, (1 << 62) - 1, (1 << 31) - 1, "x"]
[[0, 1], [1, 2], [3, 4], [5, 6]].each do |i, j|
  x = poly_nums[i]
  y = poly_nums[j]
  puts "poly_gcd=#{x.gcd(y)}"
end

lcm_pairs = [
  [0, 0], [0, 5], [5, 0], [-6, 8], [6, -8], [-6, -8],
  [12, 18], [21, 6], [1 << 10, 1 << 12]
]
lcm_pairs.each do |a, b|
  puts "lcm(#{a},#{b})=#{a.lcm(b)}"
end

# --- 3. Digest::SHA512, Digest::SHA384, Digest::SHA1 ---
lengths = [0, 1, 55, 56, 63, 64, 111, 112, 127, 128, 129, 1000, 10_000]
lengths.each do |len|
  msg = (+"")
  i = 0
  while i < len
    msg << ((65 + (i * 31 + 7) % 26).chr)
    i += 1
  end
  puts "sha1[#{len}]=#{Digest::SHA1.hexdigest(msg)}"
  puts "sha384[#{len}]=#{Digest::SHA384.hexdigest(msg)}"
  puts "sha512[#{len}]=#{Digest::SHA512.hexdigest(msg)}"
end

# Incremental streaming updates across boundary chunk sizes
chunks = ["", "a", "bcdefgh", "x" * 55, "y" * 64, "z" * 112, "w" * 129, "q" * 500]
full_msg = chunks.join

d1 = Digest::SHA1.new
d384 = Digest::SHA384.new
d512 = Digest::SHA512.new
chunks.each do |c|
  d1.update(c)
  d384.update(c)
  d512.update(c)
end
puts "stream_sha1_match=#{d1.hexdigest == Digest::SHA1.hexdigest(full_msg)}"
puts "stream_sha384_match=#{d384.hexdigest == Digest::SHA384.hexdigest(full_msg)}"
puts "stream_sha512_match=#{d512.hexdigest == Digest::SHA512.hexdigest(full_msg)}"
puts "stream_sha512_hex=#{d512.hexdigest}"
puts "stream_sha384_hex=#{d384.hexdigest}"
puts "stream_sha1_hex=#{d1.hexdigest}"

# --- 4. sprintf / format / String#% ---
puts "s_bare=#{format('%s:%s:%s', 'hello', '', 'world')}"
puts "s_pct=#{'%s-%s' % ['foo', 'bar']}"
puts "s_w10=#{format('[%10s]', 'abc')}"
puts "s_lm10p3=#{format('[%-10.3s]', 'abcdef')}"
puts "s_utf8_w=#{format('[%6s]', '日本語')}"
puts "s_utf8_p=#{format('[%-6.2s]', '日本語テスト')}"
puts "s_p0=#{format('[%.0s]', 'abc')}"
puts "s_flags=#{format('[%-+ #0s]', 'hi')}"

int_cases = [
  ["%d", 0], ["%i", -42], ["%+d", 42], ["% d", 42], ["%+ d", 42],
  ["%08d", 42], ["%08d", -42], ["%-8d", 42], ["%-08d", -42],
  ["%8.4d", 42], ["%08.4d", 42], ["%08.4d", -42],
  ["%.0d", 0], ["%+.0d", 0], ["% .0d", 0], ["%5.0d", 0], ["%05.0d", 0],
  ["%.0d", 7], ["%d", -(1 << 62)], ["%d", (1 << 62) - 1],
  ["%+22d", (1 << 62) - 1], ["%022d", -(1 << 62)]
]
int_cases.each do |f, v|
  puts "int[#{f},#{v}]=[#{format(f, v)}]"
end

inf = 1.0 / 0.0
ninf = -1.0 / 0.0
nan = 0.0 / 0.0
flt_cases = [
  ["%f", 0.0], ["%f", -0.0], ["%.0f", 0.0], ["%.0f", -0.0], ["%#.0f", 0.0],
  ["%+.2f", 0.0], ["% .2f", 0.0], ["%08.2f", -3.5], ["%08.2f", 3.5], ["%-8.2f", 3.5],
  ["%.2f", 2.675], ["%.2f", 9.999], ["%.2f", 0.9999], ["%.4f", 0.0001], ["%.4f", 0.00009],
  ["%e", 0.0], ["%e", -0.0], ["%.0e", 1.0], ["%#.0e", 1.0],
  ["%.2e", 9.999], ["%E", 1.0e15], ["%e", 1.0e-5], ["%012.2e", -3.14], ["%-12.2e", 3.14],
  ["%g", 0.0], ["%g", -0.0], ["%#g", 0.0], ["%#.0g", 0.0], ["%#.0g", -0.0],
  ["%g", 0.0001], ["%g", 0.00009], ["%g", 1.0e15], ["%G", 1.0e-5],
  ["%.2g", 9.999], ["%.1g", 9.99], ["%#.2g", 9.99], ["%#.1g", 9.99],
  ["%.5g", 7.91905000000000001], ["%#.5g", 7.91905000000000001],
  ["%.3g", 1005.0], ["%.4g", 1000.5], ["%#.4g", 1000.5],
  ["%012.4g", -0.00012], ["%+10.3g", 42.0], ["% 10.3g", 42.0],
  ["%f", inf], ["%f", ninf], ["%f", nan],
  ["%+8f", inf], ["%-8f", ninf], ["% 8g", nan],
  ["%300.2f", 1.25]
]
flt_cases.each do |f, v|
  puts "flt[#{f},#{v}]=[#{format(f, v)}]"
end

# --- 5. Kernel#Rational(String) ---
["3/4", "-12.5", "1e-3", " 6/8 ", "+0/5", "1/2.5", "-2.5e2/5"].each do |s|
  r = Rational(s)
  puts "rat[#{s}]=#{r.numerator}/#{r.denominator}"
end

puts "rat_soft=#{Rational('abc', exception: false).inspect}"

["abc", "", "3/4xyz", "1/2/3"].each do |s|
  begin
    Rational(s)
    puts "rat_bad_missed=#{s}"
  rescue ArgumentError => e
    puts "rat_bad[#{s}]=#{e.class}:#{e.message}"
  end
end
