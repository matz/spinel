# An Enumerable whose each yields several values, on a receiver known only at
# run time: the methods that see one element get the Array of the values, the
# others hand their block the values as yielded, as on a receiver of a known
# class. An Array's and a Hash's elements are taken as before.
class Pairs
  include Enumerable
  def each
    yield 3, 4
    yield 1, 2
    yield 5, 6
    self
  end
end

class Mixed
  include Enumerable
  def each
    yield 3, 4
    yield
    yield 5
    self
  end
end

class Single
  include Enumerable
  def each
    yield [3, 4]
    yield [1, 2]
    self
  end
end

class SubPairs < Pairs; end

def show(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

[Pairs.new, Mixed.new, Single.new, SubPairs.new, [[7, 8], [9, 2]], { a: 1, b: 2 }, 1].each do |o|
  next if o.is_a?(Integer)
  puts "-- #{o.class}"
  show("min_by") { o.min_by { |e| e.to_s } }
  show("min_by two") { o.min_by { |a, b| b.to_s } }
  show("max_by(2)") { o.max_by(2) { |e| e.to_s } }
  show("minmax_by") { o.minmax_by { |e| e.to_s } }
  show("minmax") { o.minmax { |a, b| a.to_s <=> b.to_s } }
  show("group_by") { o.group_by { |e| e.class } }
  show("partition") { o.partition { |a, b| b } }
  show("each_with_object") { o.each_with_object([]) { |e, out| out << e } }
  show("each_with_index") { out = []; o.each_with_index { |e, i| out << [i, e] }; out }
  show("inject") { o.inject { |a, b| [a, b] } }
  show("cycle") { out = []; o.cycle(2) { |e| out << e }; out }
  show("drop_while") { o.drop_while { |e| e.is_a?(Array) } }
  show("find") { o.find { |a, b| b == 2 } }
  show("tally") { o.tally }
  show("grep") { o.grep(Array) { |e| e.size } }
  show("grep_v") { o.grep_v(Array) }
  show("filter_map one") { o.filter_map { |a| a } }
  show("filter_map two") { o.filter_map { |a, b| b } }
  show("flat_map") { o.flat_map { |a, b| [b, a] } }
  show("count") { o.count { |a, b| b } }
  show("any?") { o.any? { |a, b| b == 2 } }
  show("all?") { o.all? { |a| a } }
  show("none?") { o.none? { |a, b| b == 6 } }
  show("one?") { o.one? { |a, b| b == 2 } }
  show("take_while") { o.take_while { |a, b| b != 2 } }
  show("find_index") { o.find_index { |a, b| b == 2 } }
  show("splat") { o.filter_map { |*a| a } }
  show("break") { o.count { |a, b| break [a, b] } }
end

# one method given both, whose parameter is boxed once the second call is read
def seconds(list) = list.filter_map { |a, b| b }
def least(list) = list.min_by { |a, b| b.to_s }
def firsts(list) = list.count { |a| a }
p seconds(Pairs.new), least(Pairs.new), firsts(Pairs.new)
p seconds([[1, 10], [2, 5]]), least([[1, 10], [2, 5]]), firsts([[nil, 1], [2, 3]])
p seconds({ k: 1 }), least(Single.new), firsts(Mixed.new)

held = Pairs.new
p held.flat_map { |a, b| [b] }
held = [[1, 2]] if held.any? { |a| a == 5 }
p held.flat_map { |a, b| [b] }
