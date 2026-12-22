# slice_after, slice_before, chunk_while, slice_when and chunk on a
# receiver held in a local that may be nil: the runs are walked as they
# are read, so an endless source answers first(n), and an Array grown
# after the call is read as it is then.
nat = Enumerator.new { |y| i = 0; loop { y << (i += 1) } }
nat = nil if ARGV.size > 99
p nat.slice_after(&:even?).first(2)
p nat.chunk_while { |a, b| b % 4 != 0 }.first(2)
p nat.slice_before { |i| i % 3 == 0 }.take(2)

class Bag
  include Enumerable
  def each
    yield 1; yield 2; yield 3; yield 4
  end
end
S = Struct.new(:a, :b)
srcs = [[1, 2, 3, 4, 6], {a: 1, b: 2, c: 4}, (1..5), (1..), Bag.new, S.new(2, 3), [3, 4].each, Enumerator.new { |y| y << 1; y << 2; y << 4 }]
srcs.each do |s0|
  s = s0
  s = nil if ARGV.size > 99
  p s.slice_after { |x| x.is_a?(Integer) ? x.even? : true }.first(2)
  p s.slice_before { |x| x.is_a?(Integer) ? x.even? : true }.first(2)
  p s.chunk_while { |a, b| a.is_a?(Integer) && b.is_a?(Integer) && b == a + 1 && b < 3 }.first(2)
  p s.slice_when { |a, b| !(a.is_a?(Integer) && b.is_a?(Integer) && b == a + 1 && b < 3) }.first(2)
  p s.chunk { |x| x.is_a?(Integer) ? x.even? : x.size }.first(2)
  (p s.slice_after { |x| x.is_a?(Integer) ? x.even? : true }.to_a.size) unless s0.is_a?(Range) && s0.end.nil?
end
[nil, 5, "ab", :sym].each do |s0|
  s = s0
  s = [1] if ARGV.size > 99
  begin
    p s.slice_after { |x| true }.first(1)
  rescue NoMethodError => e
    puts e.message
  end
  begin
    e = s.chunk_while { |a, b| true }
    puts "made"
    p e.first(1)
  rescue NoMethodError => e
    puts e.message
  end
end

s = [1, 2, 3, 4]
s = nil if ARGV.size > 99
e = s.slice_after(&:even?)
s << 5 << 6
p e.to_a
p e.size
p e.class
e.each { |g| p g }
p e.map(&:sum)
p s&.chunk_while { |a, b| b == a + 1 }&.to_a
p s.slice_when { |a, b| b != a + 1 }.to_a
p s.chunk(&:odd?).to_a
p s.slice_before(&:odd?).with_index.to_a
p s.chunk_while { |a, b| b == a + 1 }.lazy.map(&:size).first(1)
t = nil
t = [1] if ARGV.size > 99
p t&.slice_after(&:even?)
h = {a: 1, b: 2}
h = nil if ARGV.size > 99
p h.chunk_while { |x, y| true }.to_a
p h.slice_after { |k, v| v == 1 }.to_a
x = (1..)
x = nil if ARGV.size > 99
p x.chunk { |i| i % 3 == 0 }.first(3)
# a String Range is read through its items, as a materialized run is
sr = ("a".."e")
sr = nil if ARGV.size > 99
p sr.slice_after { |x| x == "b" }.first(2)
p sr.chunk_while { |a, b| b == a.succ }.to_a
p sr.slice_when { |a, b| b == "d" }.first(2)
fr = (1.0..2.0)
fr = nil if ARGV.size > 99
begin
  p fr.slice_after { |x| x > 1 }.first(1)
rescue TypeError => e
  p e.message
end
# a Hash is read through its pairs, so a block that deletes an entry ahead
# of the walk does not make it skip the next one
hd = {a: 1, b: 2, c: 3}
hd = nil if ARGV.size > 99
p hd.slice_after { |k, v| hd.delete(:a); true }.to_a
# a downto Range walks down
dd = 5.downto(1)
dd = nil if ARGV.size > 99
p dd.slice_when { |a, b| b != a - 1 }.to_a
p dd.chunk_while { |a, b| a.odd? }.to_a
