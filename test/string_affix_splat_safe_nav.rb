P = %w[%w %W].freeze
s = ARGV.empty? ? "%w[" : nil
p s&.start_with?(*P)
p s&.end_with?(*P)
p s&.end_with?(*["[", "x"])
n = ARGV.empty? ? nil : "x"
p n&.start_with?(*P)
p n&.end_with?(*P)
def cands
  puts "cands"
  ["%", "q"]
end
p s&.start_with?(*cands)
p n&.start_with?(*cands)
p s&.start_with?("z", *cands)
p s&.start_with?(*cands, "z")
p s&.start_with?(*[/%./])
p s&.start_with?(*[])
p s&.end_with?(*[])
q = %w[ab cd]
t = ARGV.empty? ? "cdef" : nil
p t&.start_with?(*q)
p t&.end_with?(*q)
begin
  p s&.start_with?(*[1])
rescue TypeError => e
  p e.message
end
begin
  p s&.end_with?(*[nil])
rescue TypeError => e
  p e.message
end
vals = ["%w[", nil, :"%Wx", "abc"]
vals.each do |v|
  p v&.start_with?(*P)
  p v&.end_with?(*P)
end
h = { a: "%w(", b: 3 }
x = h[:a]
p x.start_with?(*P)
p x&.start_with?(*P)
y = ARGV.empty? ? "%W" : 1
p y.start_with?(*P)
