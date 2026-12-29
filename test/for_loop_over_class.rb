# A `for` over a class or a module calls its own each, or raises the
# NoMethodError the call does.
class K
  def self.each = yield(:k1)
end
for x in K
  p x
end
class K
  def self.each
    yield :k2, 3
  end
end
for x, y in K
  p x, y
end
module M
  def self.each
    yield 1
    yield 2
  end
end
def t
  for x in M
    return x if x == 2
  end
end
p t
class L < K; end
for x in L
  p x
end
class K3
  def self.each = yield(1)
  def self.all
    r = []
    for x in self
      r << x
    end
    r
  end
end
class Q; end
def w(k)
  r = []
  for x in k
    r << x
  end
  r
rescue NoMethodError => e
  e.message
end
p K3.all, w(K3), w(Q), w(String)
class K3
  def self.each = yield(2)
end
p K3.all, w(K3)
module E3
  def each = yield(5)
end
Q.extend(E3)
p w(Q)
