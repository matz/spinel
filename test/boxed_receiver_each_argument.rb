# to_a(n), each_entry(n), each_with_index(n), reverse_each(n) and to_h(n) hand n to the receiver's #each, also where the
# receiver may be of several classes.
class Tens
  include Enumerable
  def each(n = 4)
    n.times { |i| yield i * 10 }
    self
  end
end

class SubTens < Tens
end

class Ones
  include Enumerable
  def each(n = 1)
    n.times { |i| yield i }
    self
  end
end

class OwnToA < Tens
  def to_a(n = 0) = [:own, n]
end

class Pairs
  include Enumerable
  def each(n = 1)
    n.times { |i| yield [i, i * i] }
    self
  end
end

def indexed(t, n, &b) = t.each_with_index(n, &b)
def listed(t, n) = t.to_a(n)

[Tens.new, SubTens.new, Ones.new, OwnToA.new].each do |t|
  p listed(t, 2)
  p t.entries(2)
  out = []
  indexed(t, 3) { |v, i| out << [v, i] }
  p out
  p t.each_with_index(2) { |v, i| out << v }.equal?(t)
  p t.each_entry(2) { |v| out << v }.equal?(t)
  t.reverse_each(3) { |v| out << v }
  p out
  p t.each_with_index(2).to_a
  p t.to_a, t.each_with_index.to_a.size
end

[Pairs.new, 5].each do |t|
  next if t == 5
  p t.to_h(3)
  p t.to_h(2) { |a, b| [b, a] }
end

# the argument is read once, after the receiver
def said(x)
  puts "said #{x}"
  x
end
[Tens.new, Ones.new].each { |t| p t.to_a(said(2)) }

# a class whose #each takes none, and an Array, refuse it
class None
  include Enumerable
  def each
    yield 1
  end
end
[None.new, [1, 2], Tens.new].each do |t|
  p listed(t, 1)
rescue ArgumentError => e
  puts e.message
end
[[1, 2], Tens.new].each do |t|
  t.each_with_index(1) { |v, i| p [v, i] }
rescue ArgumentError => e
  puts e.message
end

# the block runs as #each yields: a break ends the walk, and an error comes after the elements before it
class Late
  include Enumerable
  def each(n = 1)
    n.times { |i| yield i }
    raise "late"
  end
end
[Late.new, Ones.new].each do |t|
  p t.each_with_index(1) { break :done }
  p t.each_entry(2) { |v| break [:entry, v] }
  p t.to_h(2) { |v| break [:pair, v] }
  begin
    t.each_with_index(2) { |v, i| p [v, i] }
  rescue => e
    p e.message
  end
end
