# to_enum and enum_for by a name the run decides: a value read out of an
# object, a String, a splat that holds it, with arguments, a size block, and
# each method called at the walk.
class Box
  def initialize(v) = @v = v
  attr_reader :v
end

class Counter
  def each
    yield 1
    yield 2
  end

  def pairs(n)
    yield n, 1
    yield n, 2
    :done
  end

  def by(name) = to_enum(name) { 7 }

  def later(name) = enum_for(name, 3)

  private

  def hidden
    yield :h
  end
end

c = Counter.new
p c.enum_for(Box.new(:each).v).to_a
p c.to_enum("each").next
e = c.to_enum(Box.new(:pairs).v, 5)
p e.next, e.next
p e.to_a
begin
  e.next
  e.next
  e.next
rescue StopIteration => s
  p s.result
end
p c.by(Box.new(:each).v).size
p c.by(Box.new(:hidden).v).to_a
p c.later(Box.new(:pairs).v).to_a
args = [:pairs, 9]
p c.to_enum(*args).to_a
args = []
p c.to_enum(*args).to_a

p [3, 4].to_enum(Box.new(:map).v).with_index { |x, i| x * i }
p [3, 4, 5].to_enum(Box.new(:each_slice).v, 2).to_a
p({ a: 1 }.to_enum(Box.new(:each_pair).v).to_a)
p "ab".enum_for(Box.new(:each_char).v).to_a
p 3.enum_for(Box.new(:times).v).to_a

name = :each
late = c.to_enum(name)
name = :pairs
p late.to_a
bad = c.to_enum(Box.new(:nope).v)
begin
  bad.to_a
rescue NoMethodError => x
  puts x.message
end
