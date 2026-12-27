# The owner of a class method taken from a Class value only the run time names
# is that class's, its superclass's or the extended module's.
class P
  def self.read(x) = "P#{x}"
end
class K < P
  def self.read(x) = "K#{x}"
end
class L < P; end
module M
  def read(x) = "M#{x}"
end
class E
  extend M
end
def y(v) = yield(v)
[P, K, L, E].each do |k|
  m = y(k) { |v| v }.method(:read)
  p m.owner, m.name, m.call(1), m.arity
end
