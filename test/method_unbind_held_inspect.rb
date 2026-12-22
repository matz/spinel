# Method#unbind of Methods held in an Array: the UnboundMethod names its
# owner alone, as for a Method made unbound where it is made.
class P
  def f = 1
  alias g f
  def self.s = 1
end
class Q < P
  def <=>(o) = 0
  def <(o) = true
  def <<(o) = self
  def []=(i, v)
    v
  end
  def ==(o) = true
  def foo?(a) = a
  def bar!(a) = a
end
module M
  def mm = 1
end
class R
  include M
end
class T
  extend M
end

methods = [P.new.method(:f), Q.new.method(:f), P.new.method(:g), R.new.method(:mm),
           P.method(:s), Q.method(:s), T.method(:mm), "x".method(:upcase), "x".method(:then),
           Q.new.method(:<=>), Q.new.method(:<), Q.new.method(:<<), Q.new.method(:[]=), Q.new.method(:==),
           Q.new.method(:foo?), Q.new.method(:bar!)]
methods.each do |m|
  u = m.unbind
  puts u.inspect.sub(/ \S+:\d+>/, ">")
  puts u.to_s.sub(/ \S+:\d+>/, ">")
  p u.class
end
