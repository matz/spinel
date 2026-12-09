# spinel: int64
# Comprehensive pack and unpack edge cases across single-value extraction,
# UTF-8 codepoints, quoted-printable, BER integers, hex/bit/uuencode strings,
# and typed vs polymorphic array packing.

def err_class
  yield
  :ok
rescue => e
  e.class
end

# --- 1. unpack1: offset, truncation, cursor directives, types, zero-alloc ---
bin = [0x11223344, 0x55667788].pack("VN")
p bin.unpack1("V")
p bin.unpack1("V", offset: 0)
p bin.unpack1("N", offset: 4)
p bin.unpack1("@4N")
p bin.unpack1("x4N")
p bin.unpack1("x6X2N")
p bin.unpack1("V", offset: 8)
p err_class { bin.unpack1("V", offset: -1) }
p err_class { bin.unpack1("V", offset: 9) }

p "".unpack1("V")
p "\x01\x02".b.unpack1("V")
p "\x01".b.unpack1("VC")
p "".unpack1("Va")
p "".unpack1("U*")
p "\x80".b.unpack1("w*")
p "\x80".b.unpack1("wa")

flt_bytes = [1.5, -2.25].pack("dE")
p flt_bytes.unpack1("d")
p flt_bytes.unpack1("E", offset: 8)
p [3.5].pack("G").unpack1("G")
p [1.25].pack("e").unpack1("e")
p [1.25].pack("g").unpack1("g")
p [1.25].pack("f").unpack1("f")
p "éA".unpack1("U")
p "hello=3Dworld=\n".unpack1("M")
p [300, 42].pack("w*").unpack1("w")
p "\xab\xcd".b.unpack1("H*")
p "\xab\xcd".b.unpack1("h*")
p "\xa5".b.unpack1("B*")
p "\xa5".b.unpack1("b*")
p ["hello"].pack("u").unpack1("u")

# Verify numeric unpack1 does not trigger allocations in a tight loop.
zbuf = [0x11223344, 0x55667788].pack("VN")
zflt = [1.5, -2.25].pack("dE")
zbuf.unpack1("V")
zflt.unpack1("d")
GC.start
# Drain any pending safe-point check before snapshotting GC.count.
w = 0
while w < 2
  w += 1
end
f_v = "V"
f_at = "@4N"
f_d = "d"
c0 = GC.count
acc = 0
i = 0
while i < 20_000
  acc += zbuf.unpack1(f_v, offset: (i & 1) * 4)
  acc += zbuf.unpack1(f_at)
  i += 1
end
facc = 0.0
i = 0
while i < 20_000
  facc += zflt.unpack1(f_d, offset: 0)
  i += 1
end
c1 = GC.count
p [c1 == c0, acc > 0, facc == 30_000.0]

# --- 2. UTF-8 (U) pack and unpack ---
u_bounds = [0, 0x7f, 0x80, 0x7ff, 0x800, 0xffff, 0x10000, 0x10ffff]
u_packed = u_bounds.pack("U*")
p u_packed.encoding
p u_packed.unpack("U*") == u_bounds
dyn_u = "U" + "*"
p u_packed.unpack(dyn_u) == u_bounds
p [0x7fffffff].pack("U").bytes

# Bulk ASCII and mixed UTF-8 roundtrips
bulk_ascii = Array.new(2000) { |k| 32 + (k % 95) }
s_ascii = bulk_ascii.pack("U*")
p [s_ascii.bytesize, s_ascii.unpack("U*") == bulk_ascii, s_ascii.unpack(dyn_u) == bulk_ascii]

bulk_utf8 = Array.new(1200) { |k|
  m = k % 4
  m == 0 ? (65 + (k % 26)) : m == 1 ? (0x00c0 + (k % 64)) : m == 2 ? (0x3042 + (k % 64)) : (0x1f600 + (k % 64))
}
s_utf8 = bulk_utf8.pack("U*")
p [s_utf8.unpack("U*") == bulk_utf8, s_utf8.unpack(dyn_u) == bulk_utf8]

# Partial counts and out-of-range / malformed errors
p s_utf8.unpack("U0")
p s_utf8.unpack("U1") == [bulk_utf8[0]]
p s_utf8.unpack("U5") == bulk_utf8[0, 5]
p "éA".unpack("U1C")
p "AB".unpack("U10")
p err_class { [-1].pack("U") }
p err_class { [0x80000000].pack("U") }
["\xff", "\x80", "\xc2", "\xe0\xa0", "\xf0\x90\x80", "\xc2A"].each do |bad|
  p [err_class { bad.b.unpack("U*") }, err_class { bad.b.unpack(dyn_u) }]
end

# --- 3. Quoted-printable (M) pack and unpack ---
p [""].pack("M")
p ["plain text"].pack("M")
p ["a=b\r\n"].pack("M")
p ["trail \n\t\n"].pack("M")
p ["hello world"].pack("M0")
p ["hello world"].pack("M1")
p ["hello world"].pack("M2")
p ["hello world"].pack("M10")
p [("x" * 72)].pack("M")
p [("x" * 73)].pack("M")
p [("x" * 74)].pack("M")

p "a=3Db=3db=\nc=\r\nd".unpack1("M")
p "a=ZZ".unpack1("M")
p "a=A".unpack1("M")
p "a=".unpack1("M")
p "no equals at all".unpack1("M")
p "a=\rb".unpack1("M")

all_bytes = (0..255).to_a.pack("C*")
p [[all_bytes].pack("M").unpack1("M") == all_bytes]
bulk_text = ("The quick brown fox jumps over the lazy dog 0123456789!\n" * 40).b
p [[bulk_text].pack("M").unpack1("M") == bulk_text]
bulk_mixed = ("Hello = world \x00\x7f\x80\xff \t\n" * 100).b
p [[bulk_mixed].pack("M").unpack1("M") == bulk_mixed]

# --- 4. BER (w) pack and unpack ---
w_edges = [0, 1, 127, 128, 16383, 16384, 2097151, 2097152, 268435455, 268435456, 2**62, 2**63 - 1]
w_enc = w_edges.pack("w*")
p w_enc.unpack("w*") == w_edges
p w_enc.unpack("w0")
p w_enc.unpack("w4") == w_edges[0, 4]

w_bigs = [0, 127, 128, 2**63, 2**64, 2**100, 2**200 + 12345]
p w_bigs.pack("w*").unpack("w*") == w_bigs

w_bulk = Array.new(2000) { |k|
  m = k % 4
  m == 0 ? (k & 127) : m == 1 ? (128 + k * 7) : m == 2 ? (20000 + k * 300) : (300_000_000 + k * 1000)
}
p w_bulk.pack("w*").unpack("w*") == w_bulk

p err_class { [-1].pack("w") }
p "\x80".b.unpack("w*")
p "\x01\x80".b.unpack("w2")
p "\x81\x82\x83".b.unpack("w*")

# --- 5. B/b, H/h, u pack and unpack ---
p "".unpack1("H*")
p "".unpack1("h*")
p "".unpack1("B*")
p "".unpack1("b*")
p "".unpack1("u")

p [all_bytes.unpack1("H*")].pack("H*") == all_bytes
p [all_bytes.unpack1("h*")].pack("h*") == all_bytes
p [all_bytes.unpack1("B*")].pack("B*") == all_bytes
p [all_bytes.unpack1("b*")].pack("b*") == all_bytes

sample = "\x12\xab\xf0".b
p [sample.unpack1("H0"), sample.unpack1("H1"), sample.unpack1("H3"), sample.unpack1("H*")]
p [sample.unpack1("h0"), sample.unpack1("h1"), sample.unpack1("h3"), sample.unpack1("h*")]
p [sample.unpack1("B0"), sample.unpack1("B1"), sample.unpack1("B5"), sample.unpack1("B11")]
p [sample.unpack1("b0"), sample.unpack1("b1"), sample.unpack1("b5"), sample.unpack1("b11")]

[0, 1, 2, 3, 44, 45, 46, 90, 91, 200].each do |len|
  chunk = all_bytes[0, len]
  p [len, [chunk].pack("u").unpack1("u") == chunk]
end
p "M!".unpack1("u").bytes
p "M!!".unpack1("u").bytes
p "M!!!".unpack1("u").bytes

# --- 6. Float, Integer (with/without nil), and mixed array pack ---
fa = Array.new(64) { |k| (k - 32) * 0.25 }
%w[d D E G e g f F].each do |fmt|
  packed = fa.pack("#{fmt}*")
  unpacked = packed.unpack("#{fmt}*")
  p [fmt, packed.bytesize, unpacked == fa]
end
p [Float::NAN].pack("f").unpack1("f").nan?
p [Float::NAN].pack("e").unpack1("e").nan?
p [Float::NAN].pack("g").unpack1("g").nan?

fa_nil = [1.0, 2.0]
fa_nil[3] = 4.0
p err_class { fa_nil.pack("d*") }
p err_class { fa_nil.pack("V*") }

ia = Array.new(64) { |k| k * 1000 - 10_000 }
%w[q Q q< q> V N v n s S s< s> l L l< l> C c].each do |fmt|
  p [fmt, ia.pack("#{fmt}*").unpack("#{fmt}*").length]
end
p ia.pack("q*").unpack("q*") == ia
p ia.pack("q<*").unpack("q<*") == ia
p ia.pack("q>*").unpack("q>*") == ia
p ia.pack("d*").unpack("d*") == ia.map(&:to_f)
p ia.pack("E*").unpack("E*") == ia.map(&:to_f)
p ia.pack("G*").unpack("G*") == ia.map(&:to_f)

ia_nil = [1, 2]
ia_nil[3] = 4
p err_class { ia_nil.pack("V*") }
p err_class { ia_nil.pack("d*") }
p err_class { ia_nil.pack("U*") }
p err_class { ia_nil.pack("w*") }

pa = [1, 2, 3, 4, 5, 6, 7, 8, "tmp"]
pa.pop
%w[C c v n V N s S l L q Q d D E G f F e g U w].each do |fmt|
  r = pa.pack("#{fmt}*").unpack("#{fmt}*")
  p [fmt, r.length, r[0], r[-1]]
end
p err_class { pa.pack("V10") }
p err_class { pa.pack("d10") }
pa_bad = [1, nil]
p err_class { pa_bad.pack("V2") }
p err_class { pa_bad.pack("d2") }
