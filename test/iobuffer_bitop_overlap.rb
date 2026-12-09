# spinel: not-cruby -- CRuby 4.x raises IO::Buffer::MaskError on same-buffer overlapping in-place and!/or!/xor!; Spinel evaluates overlapping and aliased MAP_SHARED in-place bitwise ops sequentially byte-by-byte.
require 'tmpdir'

def ref_bitop_ip(bytes, dst_off, dst_len, mask_off, mask_len, op)
  out = bytes.dup
  j = 0
  i = 0
  while i < dst_len
    d = out[dst_off + i]
    m = out[mask_off + j]
    out[dst_off + i] =
      case op
      when :and! then d & m
      when :or!  then d | m
      else            d ^ m
      end
    j += 1
    j = 0 if j == mask_len
    i += 1
  end
  out
end

def buf_from_bytes(arr)
  b = IO::Buffer.new(arr.size)
  i = 0
  while i < arr.size
    b.set_value(:U8, i, arr[i])
    i += 1
  end
  b
end

# 1. Feedback-sensitive [1, 2, 3, 4] XOR first-byte slice -> [0, 2, 3, 4]
b = buf_from_bytes([1, 2, 3, 4])
b.xor!(b.slice(0, 1))
puts "fb4: #{b.get_string.bytes.inspect}"

# 2. Self masks across sizes
[1, 4, 17, 300].each do |n|
  orig = Array.new(n) { |i| (i * 53 + 11) & 0xff }
  [:and!, :or!, :xor!].each do |op|
    buf = buf_from_bytes(orig)
    buf.public_send(op, buf)
    exp = ref_bitop_ip(orig, 0, n, 0, n, op)
    if buf.get_string.bytes != exp
      puts "MISMATCH self n=#{n} op=#{op}"
    end
  end
end
puts "self masks: ok"

# 3. Overlapping slices in both directions for and!, or!, xor!
orig24 = Array.new(24) { |i| (i * 37 + 19) & 0xff }
cases = [
  [0, 16, 0, 1],
  [0, 16, 0, 3],
  [0, 16, 4, 7],
  [4, 16, 0, 7],
  [2, 20, 5, 4],
  [5, 19, 2, 5],
]
cases.each do |doff, dlen, moff, mlen|
  [:and!, :or!, :xor!].each do |op|
    buf = buf_from_bytes(orig24)
    buf.slice(doff, dlen).public_send(op, buf.slice(moff, mlen))
    exp = ref_bitop_ip(orig24, doff, dlen, moff, mlen, op)
    if buf.get_string.bytes != exp
      puts "MISMATCH slice #{[doff, dlen, moff, mlen, op].inspect}"
    end
  end
end
puts "overlapping slices: ok"

# 4. Distinct MAP_SHARED (and MAP_SHARED + untouched MAP_PRIVATE) mappings
#    of the same file alias the same bytes at different virtual addresses.
path = File.join(Dir.tmpdir, "sp_iob_bitop_overlap_#{Process.pid}.bin")
begin
  data16 = (1..16).to_a
  File.binwrite(path, data16.pack("C*"))
  File.open(path, "r+b") do |f|
    m_dst = IO::Buffer.map(f, 16, 0)
    m_msk = IO::Buffer.map(f, 1, 0)
    m_dst.xor!(m_msk)
    puts "mmap shared 16x1 xor!: #{m_dst.get_string.bytes.inspect}"
    m_dst.free
    m_msk.free
  end

  # Multi-byte mask + slices across two separate MAP_SHARED mappings
  [:and!, :or!, :xor!].each do |op|
    File.binwrite(path, orig24.pack("C*"))
    File.open(path, "r+b") do |f|
      m1 = IO::Buffer.map(f, 24, 0)
      m2 = IO::Buffer.map(f, 24, 0)
      m1.slice(0, 20).public_send(op, m2.slice(2, 3))
      exp = ref_bitop_ip(orig24, 0, 20, 2, 3, op)
      if m1.get_string.bytes != exp
        puts "MISMATCH mmap shared slice #{op}: got=#{m1.get_string.bytes.inspect} exp=#{exp.inspect}"
      end
      m1.free
      m2.free
    end
  end
  puts "mmap shared slices: ok"

  # Feedback-sensitive MAP_SHARED and! and or! (dst at offset 1 mutates mask[1])
  File.binwrite(path, [0x0f, 0xf0, 0xff, 0xff].pack("C*"))
  File.open(path, "r+b") do |f|
    m_dst = IO::Buffer.map(f, 3, 1)
    m_msk = IO::Buffer.map(f, 2, 0)
    m_dst.and!(m_msk)
    puts "mmap shared 3x2 and!: #{m_dst.get_string.bytes.inspect}"
    m_dst.free
    m_msk.free
  end

  File.binwrite(path, [0x0f, 0x00, 0x00, 0x00].pack("C*"))
  File.open(path, "r+b") do |f|
    m_dst = IO::Buffer.map(f, 3, 1)
    m_msk = IO::Buffer.map(f, 2, 0)
    m_dst.or!(m_msk)
    puts "mmap shared 3x2 or!: #{m_dst.get_string.bytes.inspect}"
    m_dst.free
    m_msk.free
  end

  # Two MAP_PRIVATE mappings of the same file have independent CoW pages
  File.binwrite(path, data16.pack("C*"))
  File.open(path, "r+b") do |f|
    m_dst = IO::Buffer.map(f, 16, 0, IO::Buffer::PRIVATE)
    m_msk = IO::Buffer.map(f, 1, 0, IO::Buffer::PRIVATE)
    m_dst.xor!(m_msk)
    puts "mmap private 16x1 xor!: #{m_dst.get_string.bytes.inspect}"
    m_dst.free
    m_msk.free
  end
ensure
  File.delete(path) if File.exist?(path)
end
