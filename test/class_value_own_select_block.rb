# A class that defines its own select, held in a variable: the call with a block is its method, no walk.
class K
  def self.select = yield(1)
  def self.pick = yield(1)
end
class Q
  def self.pick = yield(2)
end
def w(k)
  r = []
  k.pick { |x| r << x }
  r
end
def s(k)
  r = []
  k.select { |x| r << x }
  r
end
p w(K), w(Q), s(K)
