# The changing methods of an Array or a Hash, and min_by, find_index,
# take_while and their kin, answer an Enumerator with no block.
def show(r, m)
  a = r.dup
  e = a.public_send(m)
  p e, e.size, e.each { |x| x.hash; (x.is_a?(Array) ? x[1] : x).odd? ? 1 : 0 }, a
rescue => err
  puts "#{m}: #{err.class}"
end
[[3, 1, 2], { a: 2, b: 1 }, 1..3].each do |r|
  names = %i[min_by max_by minmax_by find_index take_while drop_while]
  names += %i[select! filter! reject! keep_if delete_if] unless r.is_a?(Range)
  names += %i[sort_by! map! collect! rindex] if r.is_a?(Array)
  names.each do |m|
    show r, m
    a = r.dup
    p a.public_send(m).with_index { |x, i| i.odd? ? 1 : 0 }, a
    a = r.dup
    p a.public_send(m).with_index(1) { |x, i| i > 2 }, a unless %i[min_by max_by minmax_by sort_by!].include?(m)
    a = r.dup
    p a.public_send(m).next, a.public_send(m).inspect
  end
end
h = { a: 1, b: 2 }
p h.transform_values!.with_index { |v, i| v * i }, h
p h.transform_keys!.each(&:to_s), h
a = %w[b/x a/y b/z]
a.sort_by!.with_index { |path, i| [path.start_with?("a") ? 0 : 1, -i] }
p a
p (begin; [1].freeze.map!.each { 1 }; rescue => e; e.class; end), [].sort_by!.size, [].min_by.each { 1 }, (1..).take_while.each { |x| x < 4 }, (1..).find_index.with_index { |x, i| i == 5 }
class A < Array; def each = (yield 9; self); end
p A[3, 4].map!.with_index { |x, i| x + i }

# over an object of the program: no each runs before a block is there
class Counted
  include Enumerable
  attr_reader :runs
  def each = (@runs = @runs.to_i + 1; yield 2; yield 1; self)
  def inspect = "Counted"
end
class Sized < Counted; def size = 7; end
class Endless; include Enumerable; def each = loop { yield 1 }; def inspect = "Endless"; end
names = %i[min_by max_by minmax_by find_index take_while drop_while]
[Counted, Sized].each { |k| names.each { |m| o = k.new; e = o.send(m); p [e.inspect, e.size, o.runs] } }
p Endless.new.min_by.inspect, Endless.new.take_while.with_index { |_, i| i < 3 }
p Counted.new.min_by.with_index { |_, i| -i }, Counted.new.minmax_by.each { |x| x }, Counted.new.drop_while.with_index { |_, i| i < 1 }
Two = Struct.new(:a, :b)
names.each { |m| e = Two.new(3, 4).send(m); p [e.inspect, e.size] }
