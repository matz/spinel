a = [3, 1, 4]
p (b = a; b = nil if ARGV.size > 99; b).rindex
p (b = a; b = nil if ARGV.size > 99; b).index
p (b = a; b = nil if ARGV.size > 99; b).rindex(1)
p (b = a; b = nil if ARGV.size > 99; b).index { |x| x > 3 }
s = "hello"
p (t = s; t = nil if ARGV.size > 99; t).rindex("l")
p (t = s; t = nil if ARGV.size > 99; t).upcase
begin
  p (t = s; t = nil if ARGV.size > 99; t).rindex
rescue ArgumentError => e
  p e.message
end
begin
  p (t = nil; t = s if ARGV.size > 99; t).rindex("l")
rescue NoMethodError => e
  p e.message
end
u = [s, a][ARGV.size]
p (v = u; v = nil if ARGV.size > 99; v).index("e")
w = [s, a, nil][ARGV.size + 2]
begin
  p (y = w; y = s if ARGV.size > 99; y).rindex
rescue NoMethodError => e
  p e.message
end
begin
  p (y = w; y = s if ARGV.size > 99; y).upcase
rescue NoMethodError => e
  p e.message
end
