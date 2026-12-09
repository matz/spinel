# spinel: int64
require "stringio"

# ---- 1. BigInt boundary & sign-combination edge cases ----

def show(label, val)
  puts "#{label}=#{val}"
end

# Boundary magnitudes across 64-bit, 128-bit, 512-bit, and 2048-bit limits
p62 = 2**62
p63 = 2**63
p64 = 2**64
p65 = 2**65
p127 = 2**127
p128 = 2**128
p129 = 2**129
p512 = 2**512
p2048 = 2**2048

m128 = p128 - 1
m64 = p64 - 1

# Addition & subtraction including 128->129-bit carry and cancellation
show("add_carry_pos", m128 + 1)
show("add_carry_neg", (-m128) + (-1))
show("sub_carry_neg", (-m128) - 1)
show("sub_cancel_128", m128 - m128)
show("add_cancel_128", m128 + (-m128))
show("add_64_mix", (p63 + 7) + (-p64 + 3))
show("sub_129_128", p129 - p128)
show("add_512_2048", (p2048 + p512 + 17) - (p2048 - 5))

# Multiplication across 64x64, 128x128, and multi-limb sizes
show("mul_64x64", m64 * m64)
show("mul_128x128_max", m128 * m128)
show("mul_128_neg", (-m128) * (p127 + 9))
show("mul_128_zero", m128 * 0)
show("mul_512x512", (p512 + 123456789) * (-(p512 - 987654321)))
show("mul_2048", ((p2048 + 7) * (p2048 - 7)) - (p2048 * p2048))

# Division, modulo, and remainder across all 4 sign combinations
[
  [p65 + 13, p63 + 5],
  [p128 - 5, p64 + 11],
  [p128 + 19, p127 + 3],
  [p512 + 99, p128 + 7],
  [p2048 + 31, p512 + 13],
].each_with_index do |pair, idx|
  a, b = pair[0], pair[1]
  [[a, b], [-a, b], [a, -b], [-a, -b]].each_with_index do |sp, sidx|
    x, y = sp[0], sp[1]
    q = x / y
    m = x % y
    r = x.remainder(y)
    # Verify invariants: q*y + m == x, and r has sign of x (or 0)
    ok_div = (q * y + m == x)
    show("divmod_#{idx}_#{sidx}", "#{ok_div}:#{q}:#{m}:#{r}")
  end
end

# Exact division with opposite signs (remainder == 0)
show("exact_neg_div", (-(p128 - 1) * 3) / 3)
show("exact_neg_mod", (-(p128 - 1) * 3) % 3)
show("exact_neg_rem", (-(p128 - 1) * 3).remainder(3))
show("exact_128_div", (-(3 * (p64 + 1))) / (p64 + 1))
show("exact_128_mod", (-(3 * (p64 + 1))) % (p64 + 1))

# Multi-limb remainders with divisors of 4..16 limbs and dividends near 2^(2*bits(b))
rem_pairs = [
  [(2**255) + 31, (2**96) + (2**64)],
  [(2**194) + 17, (2**96) + (2**64)],
  [(2**195) + 17, (2**96) + (2**64)],
  [(2**256) + 99, (2**128) + (2**96)],
  [(2**320) + 12345, (2**160) + (2**128)],
]
rem_pairs.each_with_index do |pair, idx|
  a, b = pair[0], pair[1]
  [[a, b], [-a, b], [a, -b], [-a, -b]].each_with_index do |sp, sidx|
    x, y = sp[0], sp[1]
    show("rem_edge_#{idx}_#{sidx}", x.remainder(y))
  end
end

# Modular exponentiation: odd/even/negative modulus, exp 0/1/big, negative base
show("powmod_128_odd", (p127 + 12345).pow(65537, p127 - 1))
show("powmod_128_even", (p127 + 12345).pow(65537, p127 + 2))
show("powmod_neg_base", (-(p127 + 12345)).pow(17, p127 - 1))
show("powmod_neg_mod", (p127 + 12345).pow(17, -(p127 - 1)))
show("powmod_exp0", (p128 + 5).pow(0, p64 + 3))
show("powmod_mod1", (p128 + 5).pow(100, 1))
show("powmod_big_exp", (p512 + 7).pow(p128 + 13, p512 + 19))
show("powmod_even_512", (p512 + 7).pow(257, p512 + 18))

# GCD across signs, zero, 128-bit, and 512-bit
g_base = p64 + 19
show("gcd_128_pp", (g_base * (p62 + 3)).gcd(g_base * (p62 + 5)))
show("gcd_128_np", (-(g_base * (p62 + 3))).gcd(g_base * (p62 + 5)))
show("gcd_128_pn", (g_base * (p62 + 3)).gcd(-(g_base * (p62 + 5))))
show("gcd_128_nn", (-(g_base * (p62 + 3))).gcd(-(g_base * (p62 + 5))))
show("gcd_128_zero", (-m128).gcd(0))
g_big = p128 + 37
show("gcd_512", (g_big * (p512 + 7)).gcd(g_big * (p512 + 11)))

# Integer.sqrt across boundaries
def check_isqrt_big(label, v)
  s = Integer.sqrt(v)
  ok = (s <= v / s) && (v / (s + 1) < s + 1)
  show(label, "#{ok}:#{s}")
end

[0, 1, 2, 3, 4].each_with_index do |v, idx|
  show("isqrt_sm_#{idx}", Integer.sqrt(v))
end
check_isqrt_big("isqrt_m64", m64)
check_isqrt_big("isqrt_p64", p64)
check_isqrt_big("isqrt_p64_p1", p64 + 1)
check_isqrt_big("isqrt_m128", m128)
check_isqrt_big("isqrt_p128", p128)
check_isqrt_big("isqrt_p128_p1", p128 + 1)
check_isqrt_big("isqrt_p512_m1", p512 - 1)
check_isqrt_big("isqrt_p512", p512)
check_isqrt_big("isqrt_p512_p1", p512 + 1)
check_isqrt_big("isqrt_p2048_m1", p2048 - 1)
check_isqrt_big("isqrt_p2048", p2048)
check_isqrt_big("isqrt_p2048_p1", p2048 + 1)
begin
  Integer.sqrt(-p128)
  show("isqrt_neg", "no_error")
rescue Math::DomainError
  show("isqrt_neg", "DomainError")
end

# Bitwise NOT (~) and ABS across all boundary widths
[
  -p2048, -(p512), -p129, -p128, -m128, -p64, -m64, -1, 0, 1,
  m64, p64, m128, p128, p129, p512, p2048
].each_with_index do |v, idx|
  show("not_abs_#{idx}", "#{~v}:#{v.abs}")
end

# Bitwise &, |, ^ across ALL 4 sign combinations including -(2**128) boundary
bit_vals = [
  p63 + 0x55aa55aa,
  m64,
  p64,
  m128,
  p128,
  p127 + 0x123456789abcdef,
  p512 + 0xdeadbeef
]
bit_vals.each_with_index do |a, i|
  b = bit_vals[(i + 1) % bit_vals.length]
  [[a, b], [-a, b], [a, -b], [-a, -b]].each_with_index do |sp, j|
    x, y = sp[0], sp[1]
    show("bit_#{i}_#{j}", "#{x & y}:#{x | y}:#{x ^ y}")
  end
end
# Specific 129-bit carry cases in two's complement bitwise ops
show("bit_carry_and", (-m128) & (-2))
show("bit_carry_xor", (-m128) ^ 1)
show("bit_carry_or", (-m128) | (-2))

# Negative right shift flooring
show("shr_neg_exact", (-p128) >> 1)
show("shr_neg_floor", (-(p128 + 1)) >> 1)
show("shr_neg_512", (-(p512 + 3)) >> 100)

# Rounding with negative precision (round, floor, ceil) including ties & negatives
r1 = p128 + 500
r2 = p128 + 499
r3 = p128 + 501
[r1, -r1, r2, -r2, r3, -r3, p512 + 5 * (10**49), -(p512 + 5 * (10**49))].each_with_index do |v, idx|
  k = idx < 6 ? -3 : -50
  show("rnd_#{idx}", "#{v.round(k)}:#{v.floor(k)}:#{v.ceil(k)}")
end
# Exact half ties
t_pos = (10**30) + 5 * (10**9)
t_neg = -t_pos
show("rnd_tie_pos", "#{t_pos.round(-10)}:#{t_pos.floor(-10)}:#{t_pos.ceil(-10)}")
show("rnd_tie_neg", "#{t_neg.round(-10)}:#{t_neg.floor(-10)}:#{t_neg.ceil(-10)}")
# Exact multiple
t_mult = -(10**30)
show("rnd_exact_neg", "#{t_mult.round(-10)}:#{t_mult.floor(-10)}:#{t_mult.ceil(-10)}")

# Base conversion to_s(2/8/10/16/36)
[0, p63, -p63, m64, -m64, p64, -p64, m128, -m128, p128, -p128, p512 + 12345, -(p2048 + 99)].each_with_index do |v, idx|
  [2, 8, 10, 16, 36].each do |base|
    show("tos_#{idx}_b#{base}", v.to_s(base))
  end
end

# Marshal roundtrip (exercises little-endian byte serialization across inline & heap sizes)
[m64, -m64, m128, -m128, p128, -p128, p512 + 77, -(p512 + 77)].each_with_index do |v, idx|
  rt = Marshal.load(Marshal.dump(v))
  show("marshal_#{idx}", rt == v)
end

# ---- 2. StringIO edge cases ----

# ungetc / ungetbyte: 1B, 4B UTF-8, 64B, 65B, 200B, self-aliased, past EOF
s = StringIO.new(+"abcdef")
s.pos = 3
s.ungetc("Z")
show("sio_ug_1", "#{s.pos}:#{s.string}")
s.ungetc("\u{1F600}")
show("sio_ug_4", "#{s.pos}:#{s.string.bytesize}")
s64 = "x" * 64
s65 = "y" * 65
s200 = "z" * 200
s2 = StringIO.new(+"hello")
s2.pos = 2
s2.ungetc(s64)
show("sio_ug_64", "#{s2.pos}:#{s2.string.bytesize}:#{s2.string.end_with?('llo')}")
s2.pos = 5
s2.ungetc(s65)
show("sio_ug_65", "#{s2.pos}:#{s2.string.bytesize}:#{s2.string.start_with?('y' * 65)}")
s2.pos = 10
s2.ungetc(s200)
show("sio_ug_200", "#{s2.pos}:#{s2.string.bytesize}:#{s2.string.start_with?('z' * 200)}")

# Self-aliased ungetc(s.string)
sa = StringIO.new(+"ABCD")
sa.pos = 2
sa.ungetc(sa.string)
show("sio_ug_alias", "#{sa.pos}:#{sa.string}")

# Past-EOF ungetc pads with NUL bytes
sp = StringIO.new(+"hi")
sp.pos = 5
sp.ungetc("!")
show("sio_ug_eof", "#{sp.pos}:#{sp.string.bytes.inspect}")
sp.pos = 8
sp.ungetbyte(65)
show("sio_ugb_eof", "#{sp.pos}:#{sp.string.bytes.inspect}")

# puts: strings with/without \n, empty, nil, integers (incl. extremes), booleans, self-alias
sw = StringIO.new
sw.puts("alpha")
sw.puts("beta\n")
sw.puts("")
sw.puts(nil)
sw.puts(0)
sw.puts(1)
sw.puts(-1)
sw.puts(-(2**62))
sw.puts((2**62) - 1)
sw.puts(true, false)
show("sio_puts", sw.string.inspect)

# Self-aliased puts(s.string)
sw2 = StringIO.new(+"xy")
sw2.pos = 2
sw2.puts(sw2.string)
show("sio_puts_alias", sw2.string.inspect)

# write(int) and print(int)
sw3 = StringIO.new
w1 = sw3.write(0)
w2 = sw3.write(-12345)
w3 = sw3.write((2**62) - 1)
sw3.print(-(2**62))
show("sio_write_int", "#{w1}:#{w2}:#{w3}:#{sw3.string}")

# readlines: empty, no trailing \n, \r\n, binary, partial gets
show("sio_rl_empty", StringIO.new("").readlines.inspect)
sr1 = StringIO.new("a\nb\nc")
show("sio_rl_notrail", "#{sr1.readlines.inspect}:#{sr1.pos}:#{sr1.lineno}")
sr2 = StringIO.new("one\r\ntwo\r\n")
show("sio_rl_crlf", "#{sr2.readlines.inspect}:#{sr2.pos}:#{sr2.lineno}")
sr3 = StringIO.new("a\n\xFF\xFE\nb\n".b)
sr3.binmode
rl_bin = sr3.readlines
show("sio_rl_bin", "#{rl_bin.length}:#{rl_bin[1].encoding.name}:#{rl_bin[1].bytes.inspect}")
sr4 = StringIO.new("L1\nL2\nL3\n")
first = sr4.gets
rest = sr4.readlines
show("sio_rl_partial", "#{first.inspect}:#{rest.inspect}:#{sr4.lineno}")

# ---- 3. IO::Buffer all 18 types, invalid types, and PAGE_SIZE ----

buf = IO::Buffer.new(128)
int_types = [
  [:U8, 250],
  [:S8, -42],
  [:u16, 60000],
  [:U16, 60001],
  [:s16, -12345],
  [:S16, -23456],
  [:u32, 3_000_000_000],
  [:U32, 3_000_000_001],
  [:s32, -1_500_000_000],
  [:S32, -1_500_000_001],
  [:u64, 10_000_000_000_000_000_000],
  [:U64, 10_000_000_000_000_000_001],
  [:s64, -5_000_000_000_000_000_000],
  [:S64, -5_000_000_000_000_000_001],
]
int_types.each do |entry|
  ty = entry[0]
  val = entry[1]
  buf.set_value(ty, 0, val)
  got = buf.get_value(ty, 0)
  show("iob_#{ty}", got)
end

flt_types = [
  [:f32, 1.5],
  [:F32, -2.25],
  [:f64, 3.141592653589793],
  [:F64, -2.718281828459045],
]
flt_types.each do |entry|
  ty = entry[0]
  val = entry[1]
  buf.set_value(ty, 0, val)
  got = buf.get_value(ty, 0)
  show("iob_#{ty}", got)
end

# Invalid type names must raise ArgumentError
[:u8, :s8, :U8x, :u160, :f16, :F16, :U1, :U99, :foo, :""].each do |bad|
  res = begin
    buf.get_value(bad, 0)
    "ok"
  rescue ArgumentError
    "ArgumentError"
  end
  show("iob_bad_#{bad}", res)
end

ps = IO::Buffer::PAGE_SIZE
show("iob_page_size_valid", ps >= 4096 && (ps & (ps - 1)) == 0)
