# spinel: gc-stress
# to_h with a block that breaks reads its receiver as the block runs: an endless one stops where the block leaves,
# and a generator's ensure runs then
def left(v) = v.to_h { |x, y| break [:left, x] if x == 4 || x == "d"; [x, y] }
def rest(v) = v.to_h { |*r| break r if r[0] == 9; [r.first, r.size] }

endless = Enumerator.new { |y| i = 0; loop { y << (i += 1); raise "read on" if i > 100 } }
p endless.to_h { |x| break x if x > 3; [x, x] }
p [1, 2].each.to_h { |x| break x if x > 3; [x, x * 2] }
p((1..).to_h { |x| break x if x > 3; [x, x] })
p((1..).each_slice(2).to_h { |a, b| break a if a > 6; [a, b] })

class Steps
  include Enumerable
  def each
    puts "each"
    yield 1, 2
    yield 3
    yield 4
    puts "end"
    self
  end
end
Pt = Struct.new(:a, :b)
[Steps.new, endless, [1, 2], [[1, 2], 4], {4 => 5}, {a: 1}, 1..3, 3.., "a".."c", "a".., Pt.new(1, 2), [[7, 8]].each_with_index, 4...4, nil].each { |v| p left(v) }
[Steps.new, [1, 2], [[1, 2], 3], {4 => 5}, 1..3, 3.., "a".."c", [[7, 8]].each_with_index].each { |v| p rest(v) }

# what a step hands back is the Hash so far, and the walk is closed however the block leaves
g = Enumerator.new do |y|
  p y.yield(1, 2)
  y << 3
ensure
  puts "closed"
end
p g.to_h { |a, b| break :never if a == 9; [a, b] }
p g.to_h { |a, b| break a if a == 3; [a, b] }
begin
  g.to_h { |a| break if a == 9; raise "no" if a == 3; [a, a] }
rescue => e
  puts e.message
end
begin
  g.to_h { |a| break if a == 9; a }
rescue TypeError => e
  puts e.message
end
begin
  (1..).to_h { |a| break if a == 9; [a] }
rescue ArgumentError => e
  puts e.message
end

def nested(v) = v.to_h { |x| break x if x > 2; [x, (1..).to_h { |y| break y * 10 if y > x; [y, y] }] }
p nested(1..2), nested(1..), nested([1, 2].each)

# a String's Enumerator walks the String as it is when the walk starts
def chars(e) = e.to_h { |x| break :unexpected if x == "z"; [x, x] }
s = +"ab"
es = [s.each_char, s.each_byte, s.each_line, s.each_grapheme_cluster]
c = s.each_char
s.replace("cd")
es.each { |e| p chars(e), e.to_h { |x| [x, 1] } }
p c.to_h { |x| break :unexpected if x == "z"; s.replace("xyz") if x == "c"; [x, x] }
p c.to_h { |x| break x if x == "y"; [x, x] }

# ...a byte and an Array's element as each one's turn comes
t = +"ab"
p t.each_byte.to_h { |x| break :unexpected if x == 0; t.replace("azy") if x == 97; [x, x] }
a = [1, 2]
[a.each, a.each_with_index, a.reverse_each, a.each_slice(2)].each do |e|
  p e.to_h { |x, i| break :unexpected if x == 0; a << 7 if a.size < 5; [x, i] }
  a.pop while a.size > 2
end
