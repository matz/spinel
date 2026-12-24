# A Method of a class's own reader (name, inspect, to_s, superclass) taken on
# a class value no fact names one class of (a parameter, `$!.class`), or on
# self in a class body or a class method, calls the reader.
class K
  def self.go = method(:name).call
  def self.go2 = self.method(:inspect)
end
module Mo
  p method(:name).call
end
class CK < Struct.new(:a, keyword_init: true)
  def self.show = inspect
end
def name_of(k) = k.method(:name)
def early_of(k) = k.method(:inspect).call
p K.go, K.go2.call, K.go2.receiver
[K, Mo, Integer].each do |k|
  m = name_of(k)
  p m.call, m.receiver, m.arity
  i = k.method(:inspect)
  p i.call, i.receiver == k
end
p CK.show, early_of(CK)
e = (Integer("x") rescue $!)
p e.class.method(:name).call, e.class.method(:to_s).call
