# A Hash or Array subclass with its own each: a method it has from Enumerable
# walks that each where it is reached by super, by send, and on an element
# of an Array that holds other values too, as on a receiver of a known class.
# A method Hash or Array defines itself still reads the table or the elements.
class Pairs < Hash
  def each
    yield [1, 2]
    yield [3, 4]
    self
  end
end

class Own < Pairs
  def map(&block) = super
  def sort_by = super { |k, _| -k }
  def min_by(&block) = super(&block)
  def group_by
    super { |k, v| v }
  end
  def inject(init) = super
  def count = super
  def first(n) = super
  def include?(x) = super
  def select = super
  def to_a = super
  def each_slice(n) = super
  def mapped = send(:map) { |k, v| k + v }
  def early = super_break
  def super_break = find_all { |k, _| break k }
  def find_all(&block) = super
end

class Plain < Hash
  def map(&block) = super
  def count = super
end

class Items < Array
  def each
    yield 7
    yield 8
    self
  end
end

class Nums
  include Enumerable
  def each
    yield [5, 6]
    self
  end
end

def show(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

own = Own.new
own[:real] = 1
own[:other] = 2
show("super map") { own.map { |k, v| [v, k] } }
show("super sort_by") { own.sort_by }
show("super min_by") { own.min_by { |k, _| -k } }
show("super group_by") { own.group_by }
show("super inject") { own.inject(0) { |sum, (k, v)| sum + k * v } }
show("super count") { own.count }
show("super first") { own.first(1) }
show("super include?") { own.include?(:real) }
show("super select") { own.select { |k, v| v == 1 } }
show("super to_a") { own.to_a }
show("super each_slice") { own.each_slice(2) { |s| p s }.class }
show("send to super") { own.mapped }
show("break out of super") { own.early }
show("send") { own.send(:map) { |k, _| k } }
show("public_send") { own.public_send(:first, 1) }

plain = Plain.new
plain[:a] = 1
show("no each map") { plain.map { |k, v| [v, k] } }
show("no each count") { plain.count }

pairs = Pairs.new
pairs[:real] = 1
pairs[:other] = 2
[pairs, Items.new([9, 9]), Nums.new, { z: 0 }, [[10, 11]], 3].each do |o|
  next puts("skip") if o.is_a?(Integer)
  puts o.class
  show("map") { o.map { |x| x } }
  show("find_all") { o.find_all { |x| x } }
  show("sort_by") { o.sort_by { |x| x.to_s } }
  show("sum") { o.sum { |x| x.is_a?(Array) ? x.size : 1 } }
  show("inject(init)") { o.inject([]) { |a, x| a + [x] } }
  show("each_slice") { o.each_slice(1).to_a }
  show("each_slice block") { out = []; o.each_slice(2) { |x| out << x }; out }
  show("each_with_index") { o.each_with_index.map { |x, i| [x, i] } }
  show("each_entry") { out = []; o.each_entry { |x| out << x }; out }
  show("first") { o.first }
  show("first(1)") { o.first(1) }
  show("sort") { o.sort_by(&:to_s) }
  show("min") { o.min }
  show("count") { o.count }
  show("drop") { o.drop(1) }
  show("zip") { o.zip([0, 1]) }
  show("reverse_each") { out = []; o.reverse_each { |x| out << x }; out }
  show("chunk_while") { o.chunk_while { true }.to_a }
  show("partition") { o.partition { |x| x } }
  show("to_a") { o.to_a }
end

# the receiver and the argument run once, in order
def pick(list, i) = (print "recv "; list[i])
def arg(n) = (print "arg "; n)
mixed = [pairs, "s", [4, 5, 6]]
p pick(mixed, 0).first(arg(1))
p pick(mixed, 2).first(arg(2))
p mixed[0]&.first
p mixed[0]&.first(arg(1))
p mixed[0]&.map { |k, v| v }
none = [pairs, nil][1]
p none&.first(arg(1))
p none&.map { |k, v| v }

# first stops each where it is, on a receiver of a known class too
class Late < Hash
  def each
    yield 7
    raise "late"
  end
end
late = Late.new
show("known first") { late.first }
show("known take") { late.take(1) }
[late, [1]].each do |o|
  show("mixed first") { o.first }
  show("mixed first(1)") { o.first(1) }
  show("mixed entries") { o.entries }
end

# the arguments of a method that hands them to each
class Args < Hash
  def each(n = 0)
    yield n
    yield n + 1
    self
  end
end
[Args.new, 3].each do |o|
  next if o.is_a?(Integer)
  show("entries(3)") { o.entries(3) }
  show("reverse_each(3)") { out = []; o.reverse_each(3) { |x| out << x }; out }
  show("each_with_index(3)") { out = []; o.each_with_index(3) { |x, i| out << [x, i] }; out }
end

# an iterator's block form answers the receiver, and a chain reads on
[pairs, [[5, 6], [7, 8]], { z: 0 }, 3].each do |o|
  next if o.is_a?(Integer)
  show("self") { [o.reverse_each { 1 }, o.each_slice(2) { 1 }, o.each_entry { 1 }].all? { |r| r.equal?(o) } }
  show("with_index") { o.map.with_index(1) { |x, i| [i, x] } }
  show("zip block") { out = []; o.zip([1, 2]) { |x| out << x }; out }
end
[pairs, [[5, 6]]].each { |o| show("lazy") { o.lazy.map { |x| x }.first(1) } unless o.is_a?(Hash) }

# `&.` asks nothing of a receiver with a nil? of its own
class Odd < Pairs
  def nil? = true
end
[Odd.new, 5].first(1).each { |o| show("nil? of its own") { o&.first(arg(1)) } }
