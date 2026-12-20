n = nil
p(n =~ /x/)
p(n.to_i)
p(n.to_s)
n = nil.to_a if ARGV.size > 99
h = nil
p(h =~ /x/)
p(h.to_a)
h = { a: 1 } if ARGV.size > 99
m = [1] if ARGV.size < 99
m = nil if ARGV.size > 98
begin
  p(m =~ /x/)
rescue NoMethodError => e
  p e.message
end
begin
  p(m.to_i)
rescue NoMethodError => e
  p e.message
end
