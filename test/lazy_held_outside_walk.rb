# eager, next, peek, cycle, each_entry, reverse_each and + of a Lazy held as a value.
class M
  include Enumerable
  def each
    yield 1, 2
    yield 3
    yield
    yield [4, 5]
  end
end
def hold(x) = x.lazy
l = hold(1..6)
m = hold(M.new)
e = l.eager
p e, e.class, e.size, e.map { |x| x * 2 }, e.next, e.next, l.select(&:even?).eager.size, l.select(&:even?).eager.to_a
p m.eager.to_a
m.eager.each { |*a| p a }
p m.map { |*a| a }.eager.to_a
q = hold(1..).map { |x| x * x }
p q.next, q.next, q.peek, q.next, q.rewind.next, q.first(2), q.next
p m.next, m.next_values, m.peek_values, m.next, m.next
begin
  m.next
rescue StopIteration => x
  puts x.message
end
r = []
w = hold([1, 2])
loop { r << w.next }
p r
c = l.cycle
p c, c.first(8), c.size, l.cycle(2), l.cycle(2).to_a, l.cycle(2).size, l.cycle(-1).size, l.cycle(-1).to_a, l.cycle(nil), hold([]).cycle.to_a, l.select(&:even?).cycle.first(5)
p m.cycle(2).to_a, m.cycle(1).map { |*a| a }.to_a, l.cycle(2) { }
p l.each_entry, m.each_entry.to_a, m.each_entry.map { |*a| a }.to_a, l.each_entry.size, l.each_entry { }.equal?(l)
p l.reverse_each, l.reverse_each.first(2), l.reverse_each.size, m.reverse_each.to_a
p l.each_slice(2).grep(Array).map(&:sum).first(2), l.each_with_index.grep(Array).first(1)

s = l + [7, 8]
p s, s.class, s.to_a, s.size, s.map { |x| x + 1 }.first(8), (l + l).select(&:odd?).to_a, (hold(1..) + [1]).first(2)

# written in place
p (1..).lazy.chunk { |x| x / 3 }.first(2)
p (1..).lazy.map { |x| x * 2 }.slice_before { |x| x % 3 == 0 }.first(2), (1..).lazy.slice_after(3).first(1)
p (1..3).lazy.cycle.map { |x| x + 1 }.first(5), (1..3).lazy.reverse_each.to_a, (1..3).lazy.each_entry.to_a
p (1..).lazy.select(&:even?).next, [3].lazy.peek
p (1..).lazy.grep(3..5).first(2), (1..9).lazy.grep(3..5) { |x| x * 2 }.to_a, (1..3).lazy.eager.map { |x| x }

class Tok
  def initialize(s) = @t = s.each_char.lazy.reject { |c| c == " " }.chunk { |c| c.match?(/\d/) }.map { |d, cs| d ? cs.join.to_i : cs.join }
  def take = @t.next
  def peek = @t.peek
  def all = @t.to_a
end
t = Tok.new("12 + 34*5")
p t.take, t.peek, t.take, t.take, t.all
