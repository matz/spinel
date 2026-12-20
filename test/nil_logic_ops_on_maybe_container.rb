# NilClass's & | ^ answer for a variable an Array or a Hash may be in, where it
# holds nil; the Array or Hash raises as before.
n = nil
p(n & true)
p(n | false)
p(n ^ true)
n = nil.to_a if ARGV.size > 99
r = n ^ 1
p r
h = nil
p(h & true)
p(h | 1)
p(h ^ nil)
h = { a: 1 } if ARGV.size > 99
@a = nil
p(@a & true)
@a = [1] if ARGV.size > 99
k = [1]
k = nil if ARGV.size > 99
begin
  p(k ^ true)
rescue NoMethodError => e
  p e.message
end
begin
  p(k & true)
rescue TypeError => e
  p e.message
end
def side = (puts "side"; true)
n2 = nil
n2 = [3] if ARGV.size > 99
p(n2 | side)
p(n2 ^ side)
hh = { b: 2 }
hh = nil if ARGV.size > 99
begin
  p(hh | 1)
rescue NoMethodError => e
  p e.message
end
