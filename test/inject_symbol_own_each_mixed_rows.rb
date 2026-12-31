# A call answered before a pass renames it (inject to the Enumerable copy of it) is answered again: the arrays the
# block of a Symbol stores into are built to hold each kind.
class Pairs
  include Enumerable
  def each
    yield [1]
    yield ["x"]
  end
  def cat = inject(&:concat)
end
class Box
  def inject = yield(5)
  def go = inject(&:succ)
  def go_with(sym) = inject(&sym)
end
def twice(x) = yield(x.inject(&:concat))
p Pairs.new.inject(&:concat)
p Pairs.new.inject([9], &:concat)
p Pairs.new.cat
p Box.new.go, Box.new.go_with(:succ)
v = ARGV.empty? ? [[1], ["y"]] : { a: 1 }
p v.inject(&:concat)
p(twice([[1], [2]]) { |r| r.size })
