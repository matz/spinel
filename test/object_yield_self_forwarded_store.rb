# A store through a block that an Object method forwards to a method that
# yields self widens the receiver, as the direct call does.
class Object
  def tap2
    yield self
  end

  def fwd2(&b) = tap2(&b)
  def fwd3(&b) = self.tap2(&b)
  def anon(&) = tap2(&)
  def called(&b) = b.call(self)
end

h = { c: 1 }
h.fwd2 { |x| x["d"] = 4 }
p h

h2 = { c: 1 }
h2.fwd3 { |x| x["d"] = 4 }
h2.anon { |x| x["e"] = 5 }
h2.tap2 { |y| y[:f] = 6 }
p h2

h3 = { c: 1 }
h3.called { |x| x["d"] = 4 }
p h3

a = [1]
a.fwd2 { |x| x << "s" }
p a
