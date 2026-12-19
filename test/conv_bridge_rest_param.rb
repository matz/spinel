# A conversion method that takes only optional arguments or a rest
# parameter is called with none, as CRuby calls it, whether the object's
# class is known where it is converted or not.
class Ti; def to_i(*a) = 9 + a.size; end
class Tn; def to_int(*a) = 7 + a.size; end
class Ts; def to_str(*a) = "12"; end
class Tf; def to_f(*a) = 2.5; end
class Th; def to_hash(*a) = {a: a.size}; end
class Tr; def to_regexp(*a) = /ab/; end
class Tq; def to_r(*a) = Rational(3, 4 + a.size); end
class Tc; def to_c(*a) = Complex(3, 4 + a.size); end
class Tm; def to_c(x = 1, *a) = Complex(x, a.size); end
def kw(**h) = h
[Ti.new, "3"].each { |o| p((Integer(o) rescue $!)) }
[Tn.new, "3"].each { |o| p((Integer(o) rescue $!)) }
[Ts.new, "4"].each { |o| p((Integer(o) rescue $!)) }
[Tf.new, 1].each { |o| p((Float(o) rescue $!)) }
[Th.new, {}].each { |o| p((kw(**o) rescue $!)) }
[Tr.new, "x"].each { |o| p((Regexp.try_convert(o) rescue $!)) }
[Tq.new, 1].each { |o| p((Rational(o) rescue $!)) }
[Tc.new, 1].each { |o| p((Complex(o) rescue $!)) }
[Tm.new, 1].each { |o| p((Complex(o) rescue $!)) }
p Integer(Tn.new), Float(Tf.new), Rational(Tq.new), Complex(Tc.new), Complex(Tm.new)
# The defaults run in declaration order, after the receiver, as Ruby runs them
module L; @log = []; def self.a = (@log << :a; 1); def self.b = (@log << :b; 2); def self.log = @log; end
class Dn; def to_int(x = L.a, y = L.b, *r) = x + y; end
class Dh; def to_hash(x = L.a, y = L.b, *r) = {x: x, y: y}; end
class Ds; def to_str(x = L.a, y = L.b, *r) = "s#{x}#{y}"; end
p [1, 2, 3, 4][Dn.new], L.log.dup
p kw(**Dh.new), L.log.dup
p({k: 1}.merge(Dh.new), L.log.dup)
p "x" + Ds.new, L.log.dup
p(("s12" == Ds.new), L.log.dup)
