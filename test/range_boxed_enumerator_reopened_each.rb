# An Enumerator made with no block from a Range a boxed value holds walks
# the Range#each that is live when it runs: the builtin one before the
# program defines its own, the program's after.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
box = { k: (1..3), j: "emi" }
m = box[:k].map
w = box[:k].each_with_object([])
c = y(1..3) { |v| v }.chunk_while { |a, b| b == a + 1 }
s = box[:k].each_slice(2)
i = box[:k].each_with_index
t = box[:j].each_char
p m.to_a, c.to_a, s.to_a
p m.next, i.to_a
# (each_slice and each_cons count their windows from the Range's size; inspect names the call)
wb = { k: (1..5), e: (1..), j: "emi" }
es = [wb[:k].each_slice(2), wb[:k].each_cons(2), wb[:e].each_slice(2), wb[:e].each_cons(3),
      (1..5).each_slice(2), (1..5).each_cons(2), (1..1).each_cons(3), wb[:k].each_cons(9)]
p es.map(&:size), es.map(&:inspect)
class Range
  def each
    yield 9
    yield 4
    :done
  end
end
p m.to_a, m.with_index.to_a
p w.each { |x, memo| memo << x }
p c.to_a, s.to_a, i.to_a
p m.map { |x| x * 2 }
p t.to_a
p box[:k].map.to_a, box[:k].select.with_index { |x, j| j > 0 }
p m.size
p es.map(&:size), es.map(&:inspect)
p es[0].to_a, es[1].to_a
