# A nil receiver's NoMethodError names the method as the program wrote it.
def each_char_index(s)
  n = 0
  s.each_char.with_index { |c, i| n += i }
  n
end
def each_char_reduce(s) = s.each_char.reduce(0) { |a, c| a + c.ord }
def each_char_map(s) = s.each_char.map { |c| c * 2 }
def each_line_map(s) = s.each_line.map { |l| l.chomp }
def chars_map(s) = s.chars.map { |c| c * 2 }

def message
  yield
rescue NoMethodError => e
  e.message
end
missing = ARGV[0]
p each_char_index("abc"), each_char_reduce("ab"), each_char_map("ab"), each_line_map("a\nb"), chars_map("ab")
puts message { each_char_index(missing) }
puts message { each_char_reduce(missing) }
puts message { each_char_map(missing) }
puts message { each_line_map(missing) }
puts message { chars_map(missing) }

# a boxed receiver
[missing, 5, "xy"].each do |v|
  puts message { v.each_char.map { |c| c.upcase }.join }
  puts message { v.each_char.with_index { |c, i| c }.to_s }
  puts message { v.each_line.map { |c| c.upcase }.join }
end
