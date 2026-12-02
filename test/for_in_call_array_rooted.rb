# spinel: gc-stress
# A `for` loop holds the Array it walks in a C temp. An Array a call answers
# (a method's, a sort's, a Hash's keys, a step's) is held by nothing else,
# and was not rooted: an allocation in the body freed it, and the loop
# stopped after the first element under SPINEL_GC_STRESS=2.
def mk = [1, 2, 3]

for x in mk
  print x.to_s
end
puts

a = [3, 1, 2]
for x in a.sort
  print "#{x}"
end
puts

h = { "b" => 2, "a" => 1 }
for k in h.keys.sort
  puts "#{k}=#{h[k]}"
end

for x in (1..10).step(3)
  print [x].inspect
end
puts

for x, y in mk.each_slice(2).to_a
  print [x, y].inspect
end
puts

class Collect
  def initialize(src) = @src = src
  def run
    out = []
    for x in @src.sort
      out << x.to_s
    end
    out
  end
end
p Collect.new([3, 1, 2]).run

def big = Array.new(20_000) { |i| i }
keep = []
sum = 0
for x in big
  keep << [x, x.to_s]
  sum += x
end
p keep.size, sum
