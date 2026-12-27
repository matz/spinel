# A lazy chain over a String Range runs the ends once, where the chain is made.
def lo = (puts "lo"; "a".dup)
def hi = (puts "hi"; "e".dup)
s = (lo..hi).lazy
puts "s"
p s.first(2), s.map { |x| x + "?" }.to_a
i = 0
while i < 2
  w = (lo...hi).lazy.select { |x| x > "a" }
  puts "w"
  p w.first(2), w.first
  i += 1
end
r = lo..hi
v = r.lazy.map { |x| x * 2 }
r = "x".."z"
p v.to_a, r.to_a
def k(a, b)
  q = (a..b).lazy.with_index.map { |x, n| x + n.to_s }
  3000.times { |j| "g#{j}" * 20 }
  q.to_a
end
p k("b" + "", "d" + "")
b = (lo..).lazy.map { |x| x + "." }
puts "b"
p b.first(3)
c = ("a"..hi).lazy.each_slice(2)
puts "c"
p c.first(1), c.to_a
