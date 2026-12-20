# method(:name) of a name respond_to_missing? answers, on an object that has a singleton method of its own (def obj.m):
# a Method that runs method_missing, as on an object without one.
class P
  def method_missing(m, *a, &b) = m.to_s.start_with?("get_") ? "dyn:#{m}#{a.inspect}" : super
  def respond_to_missing?(m, priv = false) = m.to_s.start_with?("get_") || super
  def ask(n) = method(n).call(1)
end
a = P.new
def a.special = :special
p a.method(:get_y).call
p a.method(:get_z).call(1, 2)
p a.public_method(:get_w).call
p a.ask(:get_v)
p a.method(:special).call
p((a.method(:nope) rescue $!.class))
m = a.method(:get_q)
p [m.name, m.arity]
b = P.new
p b.method(:get_b).call
class Q < P
end
q = Q.new
def q.other = 1
p q.method(:get_q).call
