# IO::Buffer bitwise operations (&, |, ^, ~, and!, or!, xor!, not!) across
# mask sizes (1, 2, 3, 4, 5, 8, 13, 127, 128, 200), buffer lengths around
# word/tile boundaries, disjoint and overlapping slices, empty buffers, and
# error cases (MaskError, AccessError, InvalidatedError).

def make_buf(n, seed)
  b = IO::Buffer.new(n)
  i = 0
  while i < n
    b.set_value(:U8, i, (i * 37 + seed) & 0xff)
    i += 1
  end
  b
end

def digest(b)
  bytes = b.get_string.bytes
  h = 0
  i = 0
  while i < bytes.size
    h = (h * 131 + bytes[i] + i) & 0x7fffff
    i += 1
  end
  [bytes.size, h, bytes.first(4), bytes.last(4)]
end

def try(label)
  r = yield
  puts "#{label}: => #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

# 1. Tiling matrix: power-of-two masks (1, 2, 4, 8), stack-tiled masks
#    (3, 5, 13, 127), and direct-chunk masks (128, 200) across exact
#    multiples, non-multiples, mask > buffer, and tile-boundary sizes.
mask_sizes = [1, 2, 3, 4, 5, 8, 13, 127, 128, 200]
buf_sizes  = [0, 1, 7, 8, 9, 15, 16, 17, 128, 255, 256, 257, 600]

mask_sizes.each do |m|
  mask = make_buf(m, m * 11 + 3)
  buf_sizes.each do |n|
    src = make_buf(n, n * 5 + 7)
    ra = src & mask
    ro = src | mask
    rx = src ^ mask

    ba = src.dup; ba.and!(mask)
    bo = src.dup; bo.or!(mask)
    bx = src.dup; bx.xor!(mask)

    unless ra.get_string == ba.get_string && ro.get_string == bo.get_string && rx.get_string == bx.get_string
      puts "MISMATCH n=#{n} m=#{m}"
    end
  end
  # Spot-check digests for representative sizes against CRuby
  [1, 17, 257, 600].each do |n|
    src = make_buf(n, n * 5 + 7)
    puts "m=#{m} n=#{n} and=#{digest(src & mask).inspect} or=#{digest(src | mask).inspect} xor=#{digest(src ^ mask).inspect}"
  end
end

# 2. Unary ~ and not! across sizes (0, 1, 7, 8, 17, 257, 600) and slices
[0, 1, 7, 8, 17, 257, 600].each do |n|
  src = make_buf(n, 19)
  inv = ~src
  ip = src.dup
  ret = ip.not!
  puts "not n=#{n} eq=#{inv.get_string == ip.get_string} same=#{ret.equal?(ip)} d=#{digest(inv).inspect}"
end
root_not = make_buf(32, 41)
sl_not = root_not.slice(5, 19)
puts "not slice: #{digest(~sl_not).inspect}"
sl_not.not!
puts "not! slice: #{digest(sl_not).inspect} root=#{digest(root_not).inspect}"

# 3. Adjacent disjoint slices of the same backing buffer (both directions)
[:and!, :or!, :xor!].each do |op|
  b1 = make_buf(32, 23)
  b1.slice(0, 16).public_send(op, b1.slice(16, 4))
  b2 = make_buf(32, 23)
  b2.slice(16, 16).public_send(op, b2.slice(0, 4))
  b3 = make_buf(32, 23)
  b3.slice(0, 13).public_send(op, b3.slice(13, 5))
  b4 = make_buf(32, 23)
  b4.slice(5, 13).public_send(op, b4.slice(0, 5))
  puts "disjoint #{op}: fwd4=#{digest(b1).inspect} bwd4=#{digest(b2).inspect} fwd5=#{digest(b3).inspect} bwd5=#{digest(b4).inspect}"
end

# 4. Overlapping slices & self-op on allocating &, |, ^
ov = make_buf(24, 53)
puts "alloc self &: #{digest(ov & ov).inspect}"
puts "alloc self |: #{digest(ov | ov).inspect}"
puts "alloc self ^: #{digest(ov ^ ov).inspect}"
puts "alloc ov fwd ^: #{digest(ov.slice(0, 16) ^ ov.slice(4, 7)).inspect}"
puts "alloc ov bwd ^: #{digest(ov.slice(4, 16) ^ ov.slice(0, 7)).inspect}"
puts "alloc ov fwd &: #{digest(ov.slice(0, 16) & ov.slice(4, 4)).inspect}"
puts "alloc ov bwd |: #{digest(ov.slice(4, 16) | ov.slice(0, 4)).inspect}"

# 5. Empty receiver, empty mask (MaskError), readonly (AccessError), invalidated slice
empty = IO::Buffer.new(0)
mask4 = IO::Buffer.for("\xaa\x55\x0f\xf0")
try("empty &") { (empty & mask4).size }
try("empty |") { (empty | mask4).size }
try("empty ^") { (empty ^ mask4).size }
try("empty and!") { r = empty.and!(mask4); [r.equal?(empty), r.size] }
try("empty or!") { r = empty.or!(mask4); [r.equal?(empty), r.size] }
try("empty xor!") { r = empty.xor!(mask4); [r.equal?(empty), r.size] }
try("empty mask &") { make_buf(8, 1) & empty }
try("empty mask |") { make_buf(8, 1) | empty }
try("empty mask ^") { make_buf(8, 1) ^ empty }
try("empty mask and!") { make_buf(8, 1).and!(empty) }
try("empty mask or!") { make_buf(8, 1).or!(empty) }
try("empty mask xor!") { make_buf(8, 1).xor!(empty) }
try("empty recv empty mask xor!") { empty.xor!(empty) }

ro = IO::Buffer.for("readonly-buffer!")
try("ro &") { digest(ro & mask4) }
try("ro and!") { ro.and!(mask4) }
try("ro or!") { ro.or!(mask4) }
try("ro xor!") { ro.xor!(mask4) }
try("ro not!") { ro.not! }

inv_root = IO::Buffer.new(16)
inv_sl = inv_root.slice(2, 8)
inv_root.free
try("inv &") { inv_sl & mask4 }
try("inv mask &") { make_buf(8, 1) & inv_sl }
try("inv xor!") { inv_sl.xor!(mask4) }
try("inv mask xor!") { make_buf(8, 1).xor!(inv_sl) }
try("inv ~") { ~inv_sl }
try("inv not!") { inv_sl.not! }
