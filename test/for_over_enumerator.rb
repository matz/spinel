# A `for` over an Enumerator walks it as its each with a block does.
# spinel: gc-stress

a = [1, 2, 3]
e = a.each
for x in e
  p x
end
p x

a = [1, 2, 3]
e = a.each
r = (for x in e do p x; break x * 10 if x == 2 end)
p r

def walk(e) = (for q in e; p q; end)
walk([1, 2, 3].each_slice(2)); walk([1].each); walk(1.upto(3))

for i, v in [4, 5].each_with_index do p [i, v] end

e = [4, 5].each_with_index
for i, v in e do p [i, v] end
for x in e do p x end

e = "abc".each_char
for c in e do next if c == "b"; puts c end

e = Enumerator.new { |y| y << 1; y.yield 2, 3; y << nil }
for x in e do p x end
for x, z in e do p [x, z] end

for x in [3, 4].each do p x end
for x in 1.step(10, 4) do p x end
for x in [3, 4].reverse_each do p x end
for k, v in({a: 1}.each) do p [k, v] end

def first_even(e)
  for x in e
    return x if x.even?
  end
  :none
end
p first_even([1, 3, 4, 5].each), first_even([1].each)
e = [1, 2].each
p((for x in e do end).equal?(e), (for x in e do end))

e = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
for n in e do break if n > 3; puts n end
p n
$g = nil
for $g in [7, 8].each do end
p $g
class C
  attr_reader :v
  def run(e) = (for @v in e do end)
end
c = C.new; c.run([1, 2].each); p c.v

total = 0
e = [1, 2, 3].each
for x in e
  for y in e
    next if y == x
    total += x * y
  end
end
p total, x, y
procs = []
for x in e do procs << -> { x } end
p procs.map(&:call)

e = [[1, [2, 3]], [4, [5, 6]]].each
for a, (b, c) in e do p a + b + c end
for a, *r in e do p [a, r] end
for a, in e do p a end
for x in [].each do end
p x
for z in [1].each do raise "boom" end rescue p $!.message

f = "a\nb\n".each_line
for l in f do p l.chomp end
for k in({a: 1, b: 2}.each_key) do p k end
for q, i in %w[a b].each.with_index(1) do puts "#{i}:#{q}" end
for t in 3.times do print t end
for t in 5.downto(3) do print t end
puts
for s in %w[x y].cycle do print s; break if s == "y" end
puts
for g in (1..5).each_slice(2) do p g end
for ch in [1, 1, 2].chunk_while { |a, b| a == b } do p ch end

e = Enumerator.new { |y| y << [1, 2, 3]; y.yield 4, 5, 6; y << 7; y.yield 8, [9, 10] }
for a, b, c in e
  p [a, b, c]
end
for a, b, c, d in e do p [a, b, c, d] end
for a, b in e do p [a, b] end
for a in e do p a end
for a, b, c in [[1, 2, 3], [4]].each do p [a, b, c] end
for a, b, c in [1, 2, 3, 4].each_slice(3) do p [a, b, c] end
for a, b, c in [1, 2, 3, 4].each_cons(3) do p [a, b, c] end
x = [[1, 2, 3], {a: 1}, [[4, 5, 6]].each]
x.each { |v| for a, b, c in v do p [a, b, c] end }
e = Enumerator.new { |y| y << [1, 2, 3]; y.yield 4, 5, 6 }
e.each { |a, b, c| p [a, b, c] }
e.each { |a, b, c, d| p [a, b, c, d] }
e.each { |a, *b| p [a, b] }
def three(v) = v.each { |a, b, c| p [a, b, c] }
three(e); three([[1, 2, 3]])
