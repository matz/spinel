# A lambda or a proc made in an instance_eval block runs on the block's
# receiver: a call there that no method answers raises naming that
# receiver, so the closure captures the self it reads, and the class the
# code is written in keeps its own layout.
class O
  def initialize(n) = (@n = n)
  def n = @n
end
o = O.new(6)
begin; o.instance_eval { -> { missing_top }.call }; rescue NameError => e; p e.message, e.receiver.n; end
begin; o.instance_eval { proc { missing_proc }.call }; rescue NameError => e; p e.message, e.receiver.n; end

class H
  def initialize(a) = (@a = [a])
  def a = @a
  def go(o) = o.instance_eval { -> { missing_h }.call }
end
begin; H.new(1).go(o); rescue NameError => e; p e.message, e.receiver.n; end

class T
  def initialize(a) = (@a = a)
  def a = @a
  def go(o) = -> { o.instance_eval { missing_l } }.call
  def go2(o) = o.instance_eval { -> { missing_m }.call }
  def go3(o) = o.instance_eval { [1].map { missing_n } }
end
t = T.new(2)
begin; t.go(o); rescue NameError => e; p e.message, e.receiver.n; end
begin; t.go2(o); rescue NameError => e; p e.message, e.receiver.n; end
begin; t.go3(o); rescue NameError => e; p e.message, e.receiver.n; end
p t.a

# a receiver of more than one class, or nil, held boxed: the closure takes
# that receiver as its self, at the top level, in a top-level def and in a
# method of another class
class P
  def initialize(m) = (@m = m)
  def m = @m
end
v = [O.new(1), P.new(2)][ARGV.size]
r = v.instance_eval { -> { missing_v }.call } rescue [$!.message, $!.receiver.class]
p r
w = [nil, O.new(3)][ARGV.size]
r = w.instance_eval { -> { missing_w }.call } rescue [$!.message, $!.receiver.inspect]
p r
r = w.instance_eval { proc { missing_x }.call } rescue [$!.message, $!.receiver.inspect]
p r
def run_on(v) = v.instance_eval { proc { missing_d }.call }
begin; run_on(v); rescue NameError => e; p e.message, e.receiver.class; end
class H
  def go2(v) = v.instance_eval { -> { missing_g }.call }
end
begin; H.new(1).go2(w); rescue NameError => e; p e.message, e.receiver.inspect; end
class K
  def self.go(v) = v.instance_eval { -> { missing_k }.call }
end
begin; K.go(w); rescue NameError => e; p e.message, e.receiver.inspect; end
