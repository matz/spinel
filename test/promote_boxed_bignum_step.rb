# spinel: int64
# step with a block on a boxed Integer that arithmetic took past 64 bits
n = [63, "s"].first + ARGV.size
[1 << n, (n + 9223372036854775800), n * 9223372036854775807, "s"].each do |x|
  x.step(x) { |v| p v } if x.is_a?(Integer)
end
x = [1 << n, "s"][ARGV.size]
x.step(x + 2, 1) { |v| p v - x }
