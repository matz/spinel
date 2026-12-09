# spinel: int64
# spinel: share
# spinel: gc-minor
# Edge cases for Array#pack and String#unpack buffer/loop optimizations.

def id(x) = x
id([1]); id("s"); id(1.0)

# 1. a/A/Z/@/x/X padding, zero/star counts, shrinking/expanding @, embedded NULs
p ["hi"].pack("a0")
p ["hi"].pack("a5")
p ["hi"].pack("A5")
p ["hi"].pack("Z5")
p ["hi"].pack("Z*")
p ["a\x00b"].pack("a6")
p ["hi"].pack("a200").bytesize
p ["hi"].pack("A200").bytesize
p ["hi"].pack("A200")[2, 5]
p ["hi"].pack("Z200").bytesize
p [65, 66].pack("C@0C")
p [65, 66].pack("C@*C")
p [65, 66].pack("C@100C").bytesize
p [65, 66].pack("C@100C").bytes[0..2] + [65, 66].pack("C@100C").bytes[-2..-1]
p [65, 66, 67, 68, 69].pack("CCCC@2C")
p [65, 66, 67, 68].pack("Cx0Cx*Cx150C").bytesize
p [65, 66, 67, 68, 69].pack("CCCCX2C")
p "abcdef".unpack("x2a2x*a*")
p "abcdef".unpack("x0a3")
p "abcdef".unpack1("x3C")
p ["ab"].pack("a2", buffer: +"PRE:")

# 2. Base64 m / m0 encode & decode (strict + non-strict + wraps + errors)
p [""].pack("m0")
p [""].pack("m")
p ["a"].pack("m0")
p ["ab"].pack("m0")
p ["abc"].pack("m0")
p ["abcdefg"].pack("m3")
p ["abcdefg"].pack("m4")
p ["abcdefg"].pack("m6")
p ["abcdefg"].pack("m*")
p ["hi"].pack("m10000000000")
raw_b64 = ((0..255).map { |i| i.chr }.join * 2)
enc_m0 = [raw_b64].pack("m0")
enc_m  = [raw_b64].pack("m")
p enc_m0.bytesize
p enc_m.bytesize
p (enc_m0.unpack1("m0") == raw_b64)
p (enc_m.unpack1("m") == raw_b64)
p "  aGVs\r\nbG8=\nignored".unpack1("m")
p "aGVsbG8".unpack1("m")
p "aGVsbG".unpack1("m")
p "aGVsb".unpack1("m")
p "".unpack1("m0")
["abc", "AA=A", "AB==", "AA==AAAA", "aG!s"].each do |bad|
  p (bad.unpack1("m0") rescue [$!.class, $!.message])
end

# 3. H/h and B/b pack & unpack (even, odd, partial, zero, bulk)
p ["ab"].pack("H0")
p ["abc"].pack("H*")
p ["abc"].pack("h*")
p ["abcd"].pack("H3")
p ["abcd"].pack("h3")
p ["a"].pack("H5")
p ["a"].pack("h5")
p "ab".unpack("H0")
p "ab".unpack("H3")
p "ab".unpack("h3")
p "ab".unpack("H3H*")
p "ab".unpack("H*")
p "ab".unpack("h*")
p "ab".unpack("B0")
p "ab".unpack("B5")
p "ab".unpack("b5")
p "ab".unpack("B12")
p "ab".unpack("b12")
p "ab".unpack("B*")
p "ab".unpack("b*")
p ["0110000101100010"].pack("B*")
p ["1000011001000110"].pack("b*")
p ["011000010110"].pack("B12")
p ["100001100100"].pack("b12")
p ["01100001"].pack("B5")
p ["10000110"].pack("b5")
hex_rt = [raw_b64.unpack1("H*")].pack("H*")
hex_lo = [raw_b64.unpack1("h*")].pack("h*")
bit_hi = [raw_b64.unpack1("B*")].pack("B*")
bit_lo = [raw_b64.unpack1("b*")].pack("b*")
p [hex_rt == raw_b64, hex_lo == raw_b64, bit_hi == raw_b64, bit_lo == raw_b64]

# 4. u (uuencode) pack & unpack (empty, short, exact 45, multi-line, binary)
p [""].pack("u")
p ["a"].pack("u")
p ["ab"].pack("u")
p ["abc"].pack("u")
p ["x" * 45].pack("u")
p ["x" * 46].pack("u")
uu_rt = [raw_b64].pack("u").unpack1("u")
p (uu_rt == raw_b64)

# 5. Bulk numeric pack & unpack (typed + poly arrays, int + float, endianness)
n = 300
i_arr = Array.new(n) { |i| i * 17 + 3 }
s_arr = Array.new(n) { |i| (i - 150) * 100 }
f_arr = Array.new(n) { |i| (i - 150) * 0.25 }
p_arr = i_arr.map { |x| id(x) }
pf_arr = f_arr.map { |x| id(x) }

c_bytes = i_arr.pack("C*")
p [c_bytes.bytesize, c_bytes.unpack("C*") == i_arr.map { |x| x & 255 }, c_bytes.unpack(id("C*")) == i_arr.map { |x| x & 255 }]

v_bytes = i_arr.pack("V*")
vp_bytes = p_arr.pack("V*")
p [v_bytes == vp_bytes, v_bytes.unpack("V*") == i_arr, v_bytes.unpack(id("V*")) == i_arr]

n_bytes = i_arr.pack("N*")
p [n_bytes.unpack("N*") == i_arr, n_bytes.unpack(id("N*")) == i_arr]

s_le = s_arr.pack("s<*")
s_be = s_arr.pack("s>*")
p [s_le.unpack("s<*") == s_arr, s_be.unpack("s>*") == s_arr, s_le.unpack(id("s<*")) == s_arr]

l_le = s_arr.pack("l<*")
l_be = s_arr.pack("l>*")
p [l_le.unpack("l<*") == s_arr, l_be.unpack("l>*") == s_arr]

q_le = s_arr.pack("q<*")
q_be = s_arr.pack("q>*")
p [q_le.unpack(id("q<*")) == s_arr, q_be.unpack(id("q>*")) == s_arr]

d_nat = f_arr.pack("d*")
d_le  = f_arr.pack("E*")
d_be  = f_arr.pack("G*")
dp_le = pf_arr.pack("E*")
f_le  = f_arr.pack("e*")
f_be  = f_arr.pack("g*")
p [d_le == dp_le, d_nat.unpack("d*") == f_arr, d_le.unpack("E*") == f_arr, d_be.unpack("G*") == f_arr, f_le.unpack("e*") == f_arr, f_be.unpack("g*") == f_arr]

# Shifted integer array pack and Q* unsigned 64-bit unpack
shifted = [0, 1, 2, 3, 4, 5]
shifted.shift
shifted.shift
p shifted.pack("C*")
p shifted.pack("V*").unpack("V*")
q_big_le = ("\x00\x00\x00\x00\x00\x00\x00\x00" +
            "\xff\xff\xff\xff\xff\xff\xff\x7f" +
            "\x00\x00\x00\x00\x00\x00\x00\x80" +
            "\xff\xff\xff\xff\xff\xff\xff\xff").b
q_big_be = ("\x00\x00\x00\x00\x00\x00\x00\x00" +
            "\x7f\xff\xff\xff\xff\xff\xff\xff" +
            "\x80\x00\x00\x00\x00\x00\x00\x00" +
            "\xff\xff\xff\xff\xff\xff\xff\xff").b
p q_big_le.unpack("Q<*")
p q_big_be.unpack("Q>*")
p (q_big_le * 8).unpack(id("Q<*")).length
p (q_big_le * 8).unpack(id("Q<*")).last

# Short input nil padding and unpack1 with short leading directive
p "a".unpack("CC")
p "a".unpack(id("CC"))
p "ab".unpack1("VC")
p "ab".unpack1(id("VC"))

# 6. Bogus huge counts raise ArgumentError without OOM
p ([1].pack("C10000000000") rescue [$!.class, $!.message])
p ([1].pack("V10000000000") rescue [$!.class, $!.message])
p ([1.0].pack("d10000000000") rescue [$!.class, $!.message])
p ([id(1)].pack("Q10000000000") rescue [$!.class, $!.message])
p ([id(1.0)].pack("E10000000000") rescue [$!.class, $!.message])
p ("abc".unpack("x10000000000") rescue [$!.class, $!.message])
p ("abc".unpack("@10000000000") rescue [$!.class, $!.message])
p ("abc".unpack("X10000000000") rescue [$!.class, $!.message])
