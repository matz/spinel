# spinel: int64
# A signed 64-bit read (:s64, :S64) is a machine word, so a method answering
# one answers an Integer, not a box, and the read lowers inline like the
# narrower types. An unsigned 64-bit read (:u64, :U64) can be past the word
# and still answers a Bignum there.

def s_at(b, i)
  b.get_value(:s64, i * 8)
end

def big_s_at(b, i)
  b.get_value(:S64, i * 8)
end

def u_at(b, i)
  b.get_value(:u64, i * 8)
end

def max_s(b, n)
  m = s_at(b, 0)
  i = 1
  while i < n
    v = s_at(b, i)
    m = v if v > m
    i += 1
  end
  m
end

vals = [-1, 2**62 + 5, -(2**63), 2**63 - 1, 0, 123456789012]
b = IO::Buffer.new(vals.length * 8)
vals.each_with_index { |v, i| b.set_value(:s64, i * 8, v) }

vals.length.times do |i|
  puts "#{i}: s64=#{s_at(b, i)} S64=#{big_s_at(b, i)} u64=#{u_at(b, i)}"
end
p max_s(b, vals.length)
p s_at(b, 0) + 1
p big_s_at(b, 4) - 7

begin
  b.get_value(:s64, b.size - 4)
rescue => e
  puts "#{e.class}: #{e.message}"
end
begin
  b.get_value(:S64, -8)
rescue => e
  puts "#{e.class}: #{e.message}"
end
