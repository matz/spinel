# `method(:name)` of a name nothing has raises NameError where it runs, also
# when the Method is not used.
def t
  yield
  puts "no error"
rescue NameError => e
  puts e.message
  p e.name
end
class K
  def go = (method(:zz); 1)
  def go2 = self.method(:zz2)
  def self.h = method(:yy)
  def pub = public_method(:pp2)
  def have = method(:go).arity
end
class L < K; end
t { K.new.go }
t { L.new.go }
t { K.new.go2 }
t { K.h }
t { K.new.pub }
t { "s".method(:qq); 1 }
t { nil.method(:qq2); 1 }
t { x = K.new; x.method(:vv); 1 }
t { K.method(:uu); 1 }
t { K.new.instance_eval { method(:iev); 1 } }
def side = (puts("recv"); K.new)
t { side.method(:se); 1 }
p K.new.have
