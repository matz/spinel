# Hash#== and eql? ask the operand for a public to_hash, a def or a reader.
class H
  attr_reader :to_hash
  def ==(o) = true
end
class P
  def to_hash = {}
  def ==(o) = true
  private :to_hash
end
class Q
  def to_hash = {}
  def ==(o) = true
end
class R < Q
  private :to_hash
end
class Z
  def to_hash(x) = x
  def ==(o) = true
end
x = [H.new, P.new, Q.new, R.new, Z.new, 1]
x.each { |e| p({a: 1} == e) }
class A
  def to_hash = {a: 1}
  def ==(o) = true
end
class U < A
  undef to_hash
end
class V < U
  def to_hash = {}
end
class W < U
end
[A.new, U.new, V.new, W.new, 1].each { |e| p({a: 1} == e, {a: 1} != e) }
