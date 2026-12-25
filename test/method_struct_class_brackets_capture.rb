# A Method of a Struct's or a Data class's [] constructs as its new does, and both are
# singleton methods of the class, owned by its singleton class.
S = Struct.new(:x)
p S.method(:new).owner
D = Data.define(:a)
p D.method(:new).owner, D.method(:[]).owner
p S.method(:[]).inspect, S.method(:new).inspect
m = S.method(:[])
p m.call(5).x, m.arity, m.owner, m.name, m.receiver
u = m.unbind
p u.owner
p u.inspect
p u.bind(S).call(9)
K = Struct.new(:a, :b, keyword_init: true)
p K.method(:[]).call(a: 1, b: 2)
class P; def initialize(x) = (@x = x); end
p P.method(:new).owner, P.method(:new).inspect
