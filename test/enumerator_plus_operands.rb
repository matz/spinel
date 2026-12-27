# Enumerator#+ takes any operand and reads its sources when it is walked.
a = [1, 2]
e = a.each
b = [3]
g = e + b
a << 9
b << 4
p g.to_a, g.class, g

p (e + []).to_a, (e + ["x", nil]).to_a, (e + (5..6)).to_a, (e + {k: 1}).to_a
p (e + [3] + [4].each).to_a
p e.method(:+).call([3]).to_a, e.method(:+).owner

lazy = Enumerator.new { |y| puts "run"; y << 1 }
h = lazy + [2]
puts "made"
p h.to_a

p ([1].cycle + [2]).first(3)

# its each runs the block
(e + [7].each).each { |x| p x }
(e + [[3, 4]]).each { |x, y| p [x, y] }

bad = e + 5
puts "made"
begin
  bad.to_a
rescue NoMethodError => x
  puts x.message
end

def join(x, y) = x + y
p join([1].each, ["s"]).to_a, join(1, 2)
