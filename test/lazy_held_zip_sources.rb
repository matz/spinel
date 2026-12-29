# A zip of a Lazy held as a value reads an argument of any kind, an endless one a value at a time.
z = [1, 2].lazy.zip((1..).lazy.map { |x| x * 2 })
u = [1, 1].lazy.uniq
p z.to_a, u.to_a
y = [1, 2, 3].lazy.zip((1..).lazy.select(&:even?), "a".., [7])
p y.first(2), y.to_a

class Src
  include Enumerable
  def each
    yield 5
    yield 6
  end
end
z = [1, 2, 3].lazy.zip(Src.new, { a: 1 }, "b".."c")
p z.to_a
begin
  p [1].lazy.uniq.zip(3).to_a
rescue TypeError => e
  puts e.message
end

z = [5].lazy.with_index.zip([9])
p z.map { |x| x }.to_a, z.to_a
z.each { |x| p x }

class Both
  def to_ary = [7, 8]
  def each = raise("each")
end
class Only
  def to_ary = [7, 8]
end
r = [1, 2, 3].lazy.zip(Both.new, Only.new)
p r.to_a

g = Enumerator.new(2) { |y| y << 7; raise "extra read" }
r = [1].lazy
p r.zip(g).first
class Each
  def each
    yield 5
  end
end
q = [1, 2].lazy.zip(Each.new)
p q.to_a

g = Enumerator.new { |y| y.yield(7, 8); y.yield([1, 2]); y.yield }
r = [1, 2, 3].lazy.zip(g)
p r.to_a
