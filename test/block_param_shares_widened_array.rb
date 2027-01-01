# a block parameter bound to an argument Array the method hands it (each_with_object, a &block called with it) is that Array, also where promote mode boxes its elements
class M
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def seeded(n) = each_with_object([n]) { |v, m| m << v }
  def in_local(n)
    memo = [n]
    each_with_object(memo) { |v, m| m.push(v) }
    memo
  end
  def seen(n)
    out = []
    each_with_object([n]) { |v, m| out << m.first + v }
    out
  end
  def slices = each_slice(2).to_a
end
m = M.new
p m.seeded(1)
p m.in_local(5)
p m.seen(7)
p m.slices
p m.seeded(2**70)

class Kept
  def run(memo, &blk)
    @blk = blk
    blk.call(1, memo)
    blk.call(2, memo)
    memo
  end
  def hand(memo, &blk) = run(memo, &blk)
  def again(memo) = @blk.call(3, memo)
  def f(n) = run([n]) { |v, m| m << v }
  def g(n) = hand([n]) { |v, m| m << v }
end
k = Kept.new
p k.f(1)
p k.g(1)
p k.again([4])
