# What each stage of a Lazy held as a value hands to the next one, and the arguments
# the stages take, as in CRuby.

r = [0].lazy.flat_map { (1..).lazy }
p r.first
s = [1, 2].lazy.flat_map { |x| (1..3).lazy.map { |y| puts "b#{x}#{y}"; y } }
p s.first

class Pair
  def to_ary = [7, 8]
end
r = [1].lazy.flat_map { Pair.new }
p r.to_a

r = [5, 6].lazy.with_index
p r.map { |x| x }.to_a
p r.map { |x, i| [x, i] }.to_a
p r.to_a
s = [5, 6].lazy.each_with_object([])
p s.map { |x| x }.to_a
t = [5, 6].lazy.with_index
p t.filter_map { |x| x }.to_a, t.flat_map { |x| [x] }.to_a, t.select { |x| x }.to_a
t.each { |x| p x }

class N
  def to_int = 3
end
r = [5, 6, 7].lazy.with_index(1.5)
p r.to_a
s = [5, 6].lazy.with_index(N.new)
p s.map { |x, i| i.class }.to_a

class Src
  include Enumerable
  def each
    yield 1, 2
  end
end
r = Src.new.lazy.with_index { |x, i| p x, i }
p r.map { |*a| a }.to_a

class Half
  def to_int = 1.5
end
r = [1, 2, 3].lazy
begin
  s = r.drop(Half.new)
  p s.to_a
rescue TypeError => e
  puts e.message
end

r = [1, 2].lazy.with_object([])
p r.size
s = [1, 2].lazy.each_with_object([]).map { |x, m| x }
p s.size
t = [1, 2].lazy.select { |x| x }.with_object([])
p t.size

log = []
z = [1, 2].lazy.map { |x| log << x; x }.zip([3, 4])
p z.class, log
p z.to_a, log

a = [1, 2].lazy.uniq
z = [1, 2].lazy.zip(3..4)
p a.to_a, z.to_a

z = [1, 2, 3].lazy.zip(1.., 5..6, { a: 1 }, [9])
p z.class, z.to_a
y = [1, 2].lazy.zip([3, 4])
p y.map { |x| x }.to_a, y.map { |a, b| a + b }.first
n = [1, 2].lazy.zip([7, 8].each)
p n.to_a

r = [1, 2].lazy.flat_map { |x| [x, x * 10].lazy.with_index }
p r.to_a, r.map { |a| a }.to_a, r.first(3)
s = (1..).lazy.flat_map { |x| (1..x).lazy }
p s.first(5)

gen = Enumerator.new { |y| n = 0; loop { y << (n += 10) } }
z = [1, 2].lazy.zip(gen)
p z.to_a, z.to_a

gen = Enumerator.new { |y| y << 7 }
u = [1, 1].lazy.uniq
z = [1, 2, 3].lazy.zip(gen, 4..)
p u.to_a, z.to_a, z.first(2)
p gen.next

u = [3, 4].lazy.map { |x| x + 1 }.zip([1, 2]).with_index
p u.first(1), u.to_a, u.size
w = (1..).lazy.zip((5..).lazy.map { |x| x }.first(2))
p w.first(3)
