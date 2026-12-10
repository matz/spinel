# spinel: int64
require "zlib"
require "stringio"
require "tmpdir"

def noise(n, seed)
  x = seed
  out = String.new
  n.times do
    x = (x * 75 + 74) % 65537
    out << (x & 0xff).chr
  end
  out
end

def rev_bits(v, n)
  r = 0
  n.times do
    r = (r << 1) | (v & 1)
    v >>= 1
  end
  r
end

def canonical_codes(lens)
  counts = Array.new(16, 0)
  lens.each { |l| counts[l] += 1 if l > 0 }
  next_code = Array.new(16, 0)
  code = 0
  (1..15).each do |l|
    code = (code + counts[l - 1]) << 1
    next_code[l] = code
  end
  codes = {}
  lens.each_with_index do |l, sym|
    next if l == 0
    codes[sym] = [rev_bits(next_code[l], l), l]
    next_code[l] += 1
  end
  codes
end

class RawBitWriter
  def initialize
    @bytes = []
    @buf = 0
    @cnt = 0
  end

  def put(v, n)
    @buf |= (v << @cnt)
    @cnt += n
    while @cnt >= 8
      @bytes << (@buf & 0xff)
      @buf >>= 8
      @cnt -= 8
    end
  end

  def finish
    @bytes << (@buf & 0xff) if @cnt > 0
    @bytes.pack("C*")
  end
end

# 1. NO_COMPRESSION (level 0): stored blocks across 0, 1, 65534..65536, 140000 bytes
#    in zlib, gzip, raw, and streaming flush modes.
[0, 1, 2, 15, 65534, 65535, 65536, 140000].each do |sz|
  data = sz == 0 ? "" : noise(sz, (sz % 251) + 1)
  z = Zlib.deflate(data, Zlib::NO_COMPRESSION)
  hdr_ok = z.bytesize >= 6 && (z.getbyte(0) & 0x0f) == 8 && (((z.getbyte(0) << 8) | z.getbyte(1)) % 31) == 0
  z_rt = Zlib.inflate(z) == data
  g = Zlib.gzip(data, level: Zlib::NO_COMPRESSION)
  g_rt = Zlib.gunzip(g) == data
  raw = Zlib::Deflate.new(Zlib::NO_COMPRESSION, -Zlib::MAX_WBITS).deflate(data, Zlib::FINISH)
  raw_rt = Zlib::Inflate.new(-Zlib::MAX_WBITS).inflate(raw) == data
  puts "L0 #{sz}: hdr=#{hdr_ok} z=#{z_rt} g=#{g_rt} raw=#{raw_rt}"
end

# Streaming NO_COMPRESSION with SYNC_FLUSH / FULL_FLUSH crossing 65535 bytes
d0 = Zlib::Deflate.new(Zlib::NO_COMPRESSION)
p1 = noise(70000, 11)
p2 = "hello stored flush"
p3 = noise(66000, 19)
s0 = String.new
s0 << d0.deflate(p1, Zlib::SYNC_FLUSH)
s0 << d0.deflate(p2, Zlib::FULL_FLUSH)
s0 << d0.deflate(p3, Zlib::FINISH)
puts "L0 stream flush: #{Zlib.inflate(s0) == (p1 + p2 + p3)}"

# 2. Small inputs (0..64, 4095, 4096, 4097) at levels 0, 1, 6, 9
small_sizes = (0..64).to_a + [4095, 4096, 4097]
small_ok = small_sizes.all? do |sz|
  a = noise(sz, sz + 3)
  b = ("abcde" * (sz / 5 + 1)).byteslice(0, sz)
  [0, 1, 6, 9].all? do |lvl|
    Zlib.inflate(Zlib.deflate(a, lvl)) == a && Zlib.inflate(Zlib.deflate(b, lvl)) == b
  end
end
puts "small inputs 0..64 + 4095..4097: #{small_ok}"

# 3. LZ77 overlaps (dist == 1 RLE, dist == 2, 3, 7, 17, dist >= len, 32KB backrefs)
overlap_cases = [
  ["dist1_rle", ("a" * 500 + "\x00" * 1000 + "\xff" * 400).b],
  ["dist2", "ab" * 600],
  ["dist3", "abc" * 500],
  ["dist7", "1234567" * 300],
  ["dist17", "abcdefghijklmnopq" * 150],
  ["dist_ge_len", noise(300, 5) + "|" + noise(300, 5) + "!" + noise(258, 9) + noise(258, 9)],
  ["dist_32k_edge", noise(200, 29) + noise(32567, 31) + noise(200, 29) + "tail"],
  ["dist_32768", noise(200, 37) + noise(32568, 41) + noise(200, 37) + "tail"],
  ["dist_32769", noise(200, 43) + noise(32569, 47) + noise(200, 43) + "tail"],
]
overlap_cases.each do |name, payload|
  ok = [1, 6, 9].all? { |lvl| Zlib.inflate(Zlib.deflate(payload, lvl)) == payload }
  puts "overlap #{name}: #{ok}"
end

# 4. Dynamic Huffman block with 1..15 bit literal/length AND 1..15 bit distance codes
#    (explicitly exercises >9-bit slow path and 15-bit EOB right at EOF)
lit_lens = Array.new(258, 0)
(0..12).each { |k| lit_lens[65 + k] = k + 1 } # A..M -> lengths 1..13
lit_lens[78] = 14                              # N -> length 14
lit_lens[257] = 15                             # match len 3 -> length 15
lit_lens[256] = 15                             # EOB -> length 15

dist_lens = Array.new(16, 0)
(0..13).each { |k| dist_lens[k] = k + 1 }      # dist codes 0..13 -> lengths 1..14
dist_lens[14] = 15                             # dist code 14 (base 129, 6 extra) -> length 15
dist_lens[15] = 15                             # dist code 15 (base 193, 6 extra) -> length 15

clen_lens = Array.new(19, 0)
(0..15).each { |s| clen_lens[s] = 4 }
clen_order = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15]

bw = RawBitWriter.new
bw.put(1, 1)
bw.put(2, 2)
bw.put(lit_lens.length - 257, 5)
bw.put(dist_lens.length - 1, 5)
bw.put(19 - 4, 4)
clen_order.each { |s| bw.put(clen_lens[s], 3) }
clen_codes = canonical_codes(clen_lens)
(lit_lens + dist_lens).each { |l| c, n = clen_codes[l]; bw.put(c, n) }

lit_codes = canonical_codes(lit_lens)
dist_codes = canonical_codes(dist_lens)
expected_dyn = String.new
("ABCDEFGHIJKLMN" * 12).each_byte do |b|
  c, n = lit_codes[b]
  bw.put(c, n)
  expected_dyn << b.chr
end
# Match len 3, dist=1 (RLE overlap with 15-bit lit code)
c, n = lit_codes[257]; bw.put(c, n)
c, n = dist_codes[0]; bw.put(c, n)
expected_dyn << expected_dyn.byteslice(expected_dyn.bytesize - 1, 1) * 3
# Match len 3, dist=129 (15-bit lit code + 15-bit dist code + 6 extra bits)
c, n = lit_codes[257]; bw.put(c, n)
c, n = dist_codes[14]; bw.put(c, n); bw.put(0, 6)
expected_dyn << expected_dyn.byteslice(expected_dyn.bytesize - 129, 3)
# More literals then dist=193 (15-bit dist code 15)
("ABCDEFGHIJKLMN" * 4).each_byte do |b|
  c, n = lit_codes[b]
  bw.put(c, n)
  expected_dyn << b.chr
end
c, n = lit_codes[257]; bw.put(c, n)
c, n = dist_codes[15]; bw.put(c, n); bw.put(0, 6)
expected_dyn << expected_dyn.byteslice(expected_dyn.bytesize - 193, 3)
# 15-bit EOB right at end of stream
c, n = lit_codes[256]; bw.put(c, n)
dyn_raw = bw.finish

puts "dyn 15-bit oneshot: #{Zlib::Inflate.new(-Zlib::MAX_WBITS).inflate(dyn_raw) == expected_dyn}"

# Wrap dyn_raw in a zlib header + adler32 trailer too
dyn_zlib = [0x78, 0x9c].pack("C*") + dyn_raw + [Zlib.adler32(expected_dyn)].pack("N")
puts "dyn 15-bit zlib: #{Zlib.inflate(dyn_zlib) == expected_dyn}"

# 5. Streaming Zlib::Inflate fed 1 byte at a time, 3 bytes at a time, and random chunk sizes
def stream_inflate(stream, wbits, mode)
  inf = Zlib::Inflate.new(wbits)
  out = String.new
  pos = 0
  rng = 99
  while pos < stream.bytesize
    step = case mode
           when :one then 1
           when :three then 3
           else
             rng = (rng * 1103515245 + 12345) & 0x7fffffff
             (rng % 23) + 1
           end
    out << inf.inflate(stream.byteslice(pos, step))
    pos += step
  end
  tail = inf.finish
  [out, tail, inf.finished?, inf.total_in, inf.total_out]
end

fixed_stream = Zlib.deflate(("spinel-zlib-stream-" + "abcdefgh" * 50) * 80, 6)
fixed_expected = ("spinel-zlib-stream-" + "abcdefgh" * 50) * 80
stored_expected = noise(70000, 55)
stored_stream = Zlib.deflate(stored_expected, 0)

[
  ["dyn15_raw", dyn_raw, -Zlib::MAX_WBITS, expected_dyn],
  ["dyn15_zlib", dyn_zlib, Zlib::MAX_WBITS, expected_dyn],
  ["fixed", fixed_stream, Zlib::MAX_WBITS, fixed_expected],
  ["stored_multi", stored_stream, Zlib::MAX_WBITS, stored_expected],
].each do |label, st, wb, exp|
  [:one, :three, :rand].each do |mode|
    # Skip 1-byte-at-a-time on the 70KB stored block to keep test runtime fast; test 3-byte & rand on stored_multi,
    # and test 1-byte on a smaller stored block below!
    next if label == "stored_multi" && mode == :one
    out, tail, fin, tin, tout = stream_inflate(st + "EXTRA", wb, mode)
    ok = (out == exp && tail == "EXTRA" && fin && tin == st.bytesize && tout == exp.bytesize)
    puts "stream #{label} #{mode}: #{ok}"
  end
end

# 1-byte-at-a-time on a small stored stream too
small_stored_exp = "stored 1-byte streaming test payload 0123456789"
small_stored = Zlib.deflate(small_stored_exp, 0)
out, tail, fin, tin, tout = stream_inflate(small_stored + "TAIL", Zlib::MAX_WBITS, :one)
puts "stream stored_small one: #{out == small_stored_exp && tail == "TAIL" && fin && tin == small_stored.bytesize && tout == small_stored_exp.bytesize}"

# 6. Truncated / corrupted streams raising DataError / BufError
def expect_error(label)
  yield
  puts "err #{label}: NO_ERROR"
rescue Zlib::DataError
  puts "err #{label}: DataError"
rescue Zlib::BufError
  puts "err #{label}: BufError"
rescue Zlib::Error => e
  puts "err #{label}: #{e.class}"
end

def expect_zlib_error(label)
  yield
  puts "err #{label}: NO_ERROR"
rescue Zlib::Error
  puts "err #{label}: Zlib::Error"
end

expect_error("bad_btype3") { Zlib::Inflate.new(-Zlib::MAX_WBITS).inflate([0x07, 0x00].pack("C*")) }
expect_error("stored_bad_nlen") { Zlib::Inflate.new(-Zlib::MAX_WBITS).inflate([0x01, 0x03, 0x00, 0x00, 0x00, 0x61, 0x62, 0x63].pack("C*")) }
expect_zlib_error("stored_trunc_hdr") { Zlib.inflate([0x78, 0x9c, 0x01, 0x03].pack("C*")) }
expect_zlib_error("stored_trunc_body") { Zlib.inflate([0x78, 0x9c, 0x01, 0x05, 0x00, 0xfa, 0xff, 0x61, 0x62].pack("C*")) }
expect_zlib_error("dyn15_trunc_oneshot") { Zlib.inflate(dyn_zlib.byteslice(0, dyn_zlib.bytesize - 6)) }
expect_error("dyn15_trunc_stream_finish") do
  inf = Zlib::Inflate.new
  inf.inflate(dyn_zlib.byteslice(0, dyn_zlib.bytesize - 6))
  inf.finish
end
expect_error("bad_adler") do
  bad = dyn_zlib.dup
  bad.setbyte(bad.bytesize - 1, bad.getbyte(bad.bytesize - 1) ^ 0xff)
  Zlib.inflate(bad)
end
expect_error("bad_dist_before_start") { Zlib::Inflate.new(-Zlib::MAX_WBITS).inflate([0x4b, 0x04, 0x42, 0x00].pack("C*")) }

# Over-subscribed dynamic Huffman tree (3 symbols of length 1)
bw_over = RawBitWriter.new
bw_over.put(1, 1); bw_over.put(2, 2)
bw_over.put(0, 5); bw_over.put(0, 5); bw_over.put(0, 4) # HLIT=257, HDIST=1, HCLEN=4 -> clen order 16,17,18,0
bw_over.put(1, 3); bw_over.put(1, 3); bw_over.put(1, 3); bw_over.put(0, 3) # 3 codes of len 1 in clen tree!
expect_error("oversubscribed_clen") { Zlib::Inflate.new(-Zlib::MAX_WBITS).inflate(bw_over.finish) }

# 7. GzipWriter / GzipReader (StringIO + Dir.mktmpdir, levels 0/1/6/9, >65535 bytes)
gz_payload = noise(70000, 71) + ("gzip-repeat-" * 500)
[0, 1, 6, 9].each do |lvl|
  sio = StringIO.new
  Zlib::GzipWriter.wrap(sio, lvl) do |gz|
    gz.orig_name = "edge_#{lvl}.dat"
    gz.comment = "round3"
    gz.mtime = Time.at(1700000000)
    gz.write(gz_payload.byteslice(0, 30000))
    gz.flush
    gz.write(gz_payload.byteslice(30000, gz_payload.bytesize - 30000))
  end
  out = Zlib::GzipReader.wrap(StringIO.new(sio.string)) do |gz|
    [gz.orig_name, gz.comment, gz.mtime.to_i, gz.read.b == gz_payload.b]
  end
  puts "gzip sio L#{lvl}: #{out.inspect}"
end

Dir.mktmpdir do |dir|
  path = File.join(dir, "sample.gz")
  Zlib::GzipWriter.open(path, Zlib::NO_COMPRESSION) { |gz| gz.write(gz_payload) }
  got = Zlib::GzipReader.open(path) { |gz| gz.read }
  puts "gzip file L0: #{got.b == gz_payload.b}"
end

# 8. Zlib.adler32 edge lengths, all-0xff overflow boundary, and seeded continuation
[0, 1, 2, 15, 16, 17, 31, 32, 33, 5551, 5552, 5553, 5567, 5568, 5569, 11104, 20000].each do |len|
  buf = noise(len, (len % 199) + 1)
  puts "adler32 #{len}: #{Zlib.adler32(buf)}"
end
[5552, 5553, 11104].each do |len|
  ff = "\xff".b * len
  puts "adler32 ff #{len}: #{Zlib.adler32(ff)}"
end
part1 = noise(5560, 13)
part2 = noise(5560, 29)
puts "adler32 split: #{Zlib.adler32(part2, Zlib.adler32(part1)) == Zlib.adler32(part1 + part2)}"
puts "adler32 high_seed: #{Zlib.adler32("\xff".b * 5552, 0xfff0fff0)}"
