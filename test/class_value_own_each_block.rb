# `k.each { }` on a class held in a variable calls the class's own each.
class K
  def self.each = yield(1)
  def self.all
    r = []
    self.each do |x|
      r << x
    end
    r
  end
end
class Q; end
def w(k)
  r = []
  k.each do |x|
    r << x
  end
  r
rescue NoMethodError => e
  e.message
end
p K.all, w(K), w(Q), w(String)
class K
  def self.each = yield(2)
end
p K.all, w(K)
module E
  def each = yield(5)
end
Q.extend(E)
p w(Q)
