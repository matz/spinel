# A Symbol's Proc hands the block and the keywords it is called with to the method it names, wherever it was made.
def t = (yield rescue "#{$!.class}: #{$!.message}")

pr = :map.method(:to_proc).call
p pr.call([1, 2]) { |x| x + 1 }
m = :select.method(:to_proc)
p t { m.to_proc.call.call([1, 2]) { |x| x > 1 } }
p t { m.unbind.bind(:reject).call.call([1, 2]) { |x| x > 1 } }
p t { m.call.call([1, 2]).to_a }

# kept in a variable, read from an Array, answered by a method
a = :map.to_proc
p t { a.call([1, 2]) { |x| x + 1 } }, t { a.(([1, 2])) { |x| x - 1 } }, t { a.yield([1, 2]) { |x| x * 5 } }
names = [:map, :select]
b = names[ARGV.size].to_proc
p t { b.call([1, 2]) { |x| x + 1 } }
def made(s) = s.to_proc
p t { made(:each_slice).call([1, 2, 3], 2) { |x| p x } }
p t { names.map(&:to_proc).last.call([1, 2]) { |y| y == 1 } }
q = proc(&:map)
p t { q.call([1, 2]) { |x| x + 7 } }
five = proc { |x| x + 5 }
p t { a.call([1, 2], &five) }, t { a.call([1, 2], &nil).class }

# a method of the program
class K
  def two(a = 1, k: 0)
    yield a + k, 2
  end
  def kw(a, k: 1) = [a, k]
  def nob(x) = x * 2
  def given? = block_given?
  def opt(h) = h
  def self.cm(x) = yield(x)
  private def pv = yield(1)
end
two = :two.to_proc
p t { two.call(K.new) { |x, y| [x, y] } }, t { two.call(K.new, 5) { |x, y| [x, y] } }
p t { two.call(K.new, 5, k: 3) { |x, y| [x, y] } }, t { two.call(K.new, k: 3) { |x, y| [x, y] } }, t { two.call(K.new) }
kw = :kw.to_proc
p t { kw.call(K.new, 1) }, t { kw.call(K.new, 1, k: 9) }, t { kw.call(K.new) }, t { kw.call(K.new, 1, 2) }
p t { kw.call(K.new, 1, z: 9) }
nob = :nob.to_proc
p t { nob.call(K.new, 3) { 1 } }, t { nob.call(K.new) { 1 } }
given = :given?.to_proc
p t { given.call(K.new) }, t { given.call(K.new) { } }, t { given.call }, t { given.call(K.new, 1) { } }
opt = :opt.to_proc
p t { opt.call(K.new, a: 1) }, t { opt.call(K.new, { a: 1 }) }
cm = :cm.to_proc
p t { cm.call(K, 4) { |x| x * 10 } }
pv = :pv.to_proc
p t { pv.call(K.new) { |x| x } }

# what it says of itself, an operator's, and a block left early
p a.arity, a.lambda?, a.parameters
plus = :+.to_proc
p t { plus.call(1, 2) { } }, t { plus.call("a", "b") }
each = :each.to_proc
p t { each.call([1, 2, 3]) { |x| break x * 100 if x == 2 } }
fetch = :fetch.to_proc
p t { fetch.call({ a: 1 }, :b) { |k| k.to_s } }, t { fetch.call({ a: 1 }, :b, 3) }
