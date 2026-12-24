# A block given to a call which only a subclass's method answers: the method
# runs as a block-taking copy, which yields its values boxed.
class K
  def by_send(m, r) = public_send(m, 1) { |a| r << a }
  def by_self(r) = self.scan(2) { |a| r << a }
end

class J < K
  def scan(n) = (yield [n]; :own)
end

r = []
p J.new.by_send(:scan, r)
J.new.by_self(r)
p r, r[0][0] + r[1][0]
