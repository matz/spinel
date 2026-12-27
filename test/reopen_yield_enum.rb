# A yielding method added to Enumerator is called through its proc form: it has no function of its own.
class Enumerator
  def nx = yield(self.next)
  def twice
    yield(self.next)
    yield(self.next)
  end
  def pairs(k, &b) = b.call(k, self.next)
end
e = [1, 2, 3].each
p e.nx { _1 * 10 }
e.twice { p _1 }
p [4].each.pairs(:k) { |k, v| [k, v] }
p [5, 6].each.nx { "s#{_1}" }
def enum_call(x) = x.nx { _1 + 1 }
p enum_call([7].each)
class Enumerator
  def take_two
    a = self.next
    b = self.next
    yield a, b
  end
  def maybe = block_given? ? yield(self.next) : :none
  def thrice = 3.times { yield self.next }
  def plain = ["q" * 20, self.next]
  define_method(:defined) { ["r" * 20, self.next] }
end
p [3, 4].each.take_two { |a, b| a * b }
p [3].each.maybe, [3].each.maybe { _1 }
p [1, 2].each.maybe { break :out }
def early(e)
  e.maybe { return _1 }
  0
end
p early([9].each)
total = 0
[1, 2, 3].each.thrice { total += _1 }
p total
p [1].each.plain, [2].each.defined
