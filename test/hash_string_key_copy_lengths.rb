# Exercise both sides of the inline payload boundary, including keys
# that used a separate payload when the copy had room to grow.
lengths = [0, 1, 58, 59, 60, 61, 133, 134, 135, 136, 192, 1000, 70_000]
plain = {}
binary = {}
lengths.each do |n|
  s = "a" * n
  b = "\xff".b * n
  plain[s] = n
  binary[b] = n
  s << "!"
  b << "!"
end
GC.start

p plain.keys.map { |k| k.bytesize }
p binary.keys.map { |k| k.bytesize }
p plain.keys.all? { |k| k.frozen? && k.encoding == Encoding::UTF_8 }
p binary.keys.all? { |k| k.frozen? && k.encoding == Encoding::BINARY }
p lengths.map { |n| plain["a" * n] }
p lengths.map { |n| binary.delete("\xff".b * n) }
p binary.empty?
