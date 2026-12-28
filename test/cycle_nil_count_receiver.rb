# A cycle's receiver is the value the variable held before the count was evaluated,
# and a cycle over a Range with no end, known only at run time, is read as it is pulled.
def m(x) = x
none = m(nil)
h = { a: 1 }
p h.cycle((h = { b: 2 }; nil)).first(1), h
h = { a: 1 }
p h.cycle((h = { b: 2 }; nil))
h = { a: 1 }
p h.cycle((h = { b: 2 }; 1)).to_a
h = { a: 1 }
p h.cycle((h = { b: 2 }; m(none))).first(1)
h = { a: 1 }
p(h.cycle((h = { b: 2 }; m(none))) { |x| break x })
r = 1..2
p r.cycle((r = 5..6; nil)).first(1)
r = 1..2
p r.cycle((r = 5..6; m(none))).first(3)
a = [1]
p a.cycle((a = [2]; nil)).first(1)
a = [3, 4]
p a.max((a = [9]; m(none)))

class Holder
  def initialize = @h = { a: 1 }
  def none = (@h = { c: 3 }; nil)
  def written = @h.cycle((@h = { b: 2 }; nil)).first(1)
  def called = @h.cycle(none).first(1)
end
p Holder.new.written, Holder.new.called

def b(x) = [x, 0].first
p b(1..).cycle(nil).first(3), b(1..).cycle.first(3), b(1..).cycle(2).first(3)
p b("a"..).cycle(nil).first(2)
p b(1..).cycle(nil), b(1..).cycle, b(1..).cycle(2)
p b(1..).cycle(nil).size, b(1..).cycle(2).size, b(1..).cycle(0).to_a
p b(1..).cycle(nil).each_slice(2).first(2)
p(b(1..).cycle(nil) { |x| break x })
e = b(3..).cycle
p e.next, e.next, e.peek
p b(1..2).cycle(nil).first(3)
begin
  b(..1).cycle(nil).first(2)
rescue TypeError => x
  puts x.message
end

# the Enumerator names the Hash, whatever its count's class
def given = { a: 1 }
p given.cycle(m(nil)), given.cycle(m(2)), { a: 1 }.cycle(m(2)).to_a
g = { a: 1 }
e = g.cycle(m(2))
g[:b] = 2
p e, e.to_a, e.size
