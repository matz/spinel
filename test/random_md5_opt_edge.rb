# Edge tests for Random#bytes, Random#rand(Bignum), Digest::MD5, and Base64.urlsafe_decode64.
require "digest"
require "base64"

# --- Random#bytes ---
[0, 1, 2, 3, 4, 5, 7, 8, 15, 16, 1000].each do |n|
  a = Random.new(42).bytes(n)
  b = Random.new(42).bytes(n)
  p [n, a == b, a.bytesize == n, a.length == n, a.encoding.to_s]
end

# Negative length raises ArgumentError
begin
  Random.new(42).bytes(-1)
  puts "NO_RAISE_INST"
rescue ArgumentError
  puts "ARG_ERR_INST"
end

begin
  Random.bytes(-1)
  puts "NO_RAISE_CLASS"
rescue ArgumentError
  puts "ARG_ERR_CLASS"
end

# bytes(0) must not advance PRNG state (instance and default stream)
r1 = Random.new(7)
r1.bytes(0)
p [:bytes0_inst, r1.rand == Random.new(7).rand]

srand(19)
Random.bytes(0)
v_after0 = rand
srand(19)
p [:bytes0_default, v_after0 == rand]

# Sequential draws match across identical seeds and advance state cleanly
s1 = Random.new(31415)
s2 = Random.new(31415)
seq1 = [1, 2, 3, 4, 5, 7, 16, 33].map { |k| s1.bytes(k) }
seq2 = [1, 2, 3, 4, 5, 7, 16, 33].map { |k| s2.bytes(k) }
p [:seq_match, seq1 == seq2, s1.rand == s2.rand]

# Default Random.bytes determinism with srand
srand(123)
d1 = [0, 1, 3, 4, 5, 17, 100].map { |k| Random.bytes(k) }
srand(123)
d2 = [0, 1, 3, 4, 5, 17, 100].map { |k| Random.bytes(k) }
p [:default_bytes_match, d1 == d2]

# --- Random#rand(Bignum) ---
# Includes 128-byte stack buffer boundary ((1 << 1024) - 1 = 1024 bits, 1 << 1024 = 1025 bits)
# and heap buffer path (1 << 2048 = 2049 bits).
bounds = [
  1 << 80,
  (1 << 128) + 12345,
  (1 << 1024) - 1,
  1 << 1024,
  1 << 2048,
]
bounds.each_with_index do |bound, idx|
  ra = Random.new(42)
  rb = Random.new(42)
  ok_det = true
  ok_range = true
  20.times do
    va = ra.rand(bound)
    vb = rb.rand(bound)
    ok_det = false unless va == vb
    ok_range = false unless va.is_a?(Integer) && va >= 0 && va < bound
  end
  p [:bigint_rand, idx, ok_det, ok_range]
end

# Negative Bignum bound raises ArgumentError on Random#rand
begin
  Random.new(42).rand(-(1 << 80))
  puts "NO_RAISE_NEG_BIGINT"
rescue ArgumentError
  puts "ARG_ERR_NEG_BIGINT"
end

# Default stream Bignum rand determinism
srand(99)
bk1 = rand(1 << 2048)
srand(99)
bk2 = rand(1 << 2048)
p [:default_bigint, bk1 == bk2, bk1 >= 0 && bk1 < (1 << 2048)]

# --- Digest::MD5 ---
# RFC 1321 test vectors
[
  "",
  "a",
  "abc",
  "message digest",
  "abcdefghijklmnopqrstuvwxyz",
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789",
  "1234567890" * 8,
].each do |s|
  puts Digest::MD5.hexdigest(s)
end

# Block boundary lengths + 100KB multi-block
[55, 56, 63, 64, 65, 127, 128, 129, 100_000].each do |n|
  puts Digest::MD5.hexdigest("a" * n)
end

# Streaming update with odd chunk sizes matches one-shot on 100KB and binary bytes (with NULs)
big = "a" * 100_000
expected_big = Digest::MD5.hexdigest(big)
[1, 7, 13, 63, 64, 65, 193, 1000].each do |step|
  d = Digest::MD5.new
  off = 0
  while off < big.bytesize
    d.update(big.byteslice(off, step))
    off += step
  end
  p [:md5_stream_a, step, d.hexdigest == expected_big]
end

pattern = (0..255).to_a.pack("C*") * 5 # 1280 bytes with NULs and high bytes
expected_pat = Digest::MD5.hexdigest(pattern)
puts expected_pat
[3, 17, 63, 64, 65, 127].each do |step|
  d = Digest::MD5.new
  off = 0
  while off < pattern.bytesize
    d.update(pattern.byteslice(off, step))
    off += step
  end
  p [:md5_stream_bin, step, d.hexdigest == expected_pat]
end

# --- Base64.urlsafe_decode64 ---
p Base64.urlsafe_decode64("")
p Base64.urlsafe_decode64("aGVsbG8")
p Base64.urlsafe_decode64("aGVsbG8=")
p Base64.urlsafe_decode64("YQ")
p Base64.urlsafe_decode64("YQ==")
p Base64.urlsafe_decode64("-__-").unpack1("H*")
begin
  Base64.urlsafe_decode64("!!!!")
  puts "NO_RAISE_B64"
rescue ArgumentError
  puts "ARG_ERR_B64"
end
