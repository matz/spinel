# each_char.take(n) leaves the walk at its n-th character, as first(n)
# does, where it made every character of the String first
s = "héllo, wörld"
p s.each_char.take(3), s.each_char.take(0), s.each_char.take(100), "".each_char.take(2)
p s.each_char.take(2.9)
begin
  s.each_char.take(-1)
rescue ArgumentError => e
  p e.message
end
begin
  s.each_char.take("2")
rescue TypeError => e
  p e.message
end
o = Object.new
def o.to_int = 4
p s.each_char.take(o)
big = "ab" * 400_000
n = 0
200.times { n += big.each_char.take(3).size }
p n
taken = s.each_char.take(5)
taken << "!"
p taken, s
# first(n) shares the walk and its count
p s.each_char.first(2.9), s.each_char.first(o)
[nil, "2", :x].each do |bad|
  s.each_char.first(bad)
rescue TypeError => e
  p e.message
end
