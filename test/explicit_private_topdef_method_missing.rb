# A top-level def is a private method of Object, so a call with an explicit
# receiver (not `self.`) does not run it: the receiver's method_missing
# answers the call when its class chain has one, and the call raises
# NoMethodError "private method 'pv' called for ..." when none does.
def pv(a = 0, *r) = :top

class K; def method_missing(n, *a) = [:mm, n, a]; end
class I; end
class J < I; def method_missing(n, *a) = [:jmm, n]; end
module M; def method_missing(n, *a) = [:mod, n]; end
class A; include M; end
class C < A; end
class P; end
class S < P; def method_missing(n, *a) = n == :pv ? [:smm, n] : super; end
class Q; def method_missing(n, *a) = n == :pv ? :q : super; def respond_to_missing?(n, ip = false) = n == :pv; end

def try
  p yield
rescue NoMethodError => e
  puts e.message
end

# the receiver's chain has a method_missing, or none does
try { K.new.pv }
try { K.new.pv(1, 2) }
try { K.new.pv(*[3, 4]) }
try { I.new.pv }
try { J.new.pv }
try { A.new.pv }
try { C.new.pv }
try { P.new.pv }
try { S.new.pv }
try { Q.new.pv }

# a call that reaches private methods runs the def
try { I.new.send(:pv, 5) }
try { K.new.send(:pv, 5) }
try { I.new.__send__(:pv) }

# public_send reaches only public methods
try { K.new.public_send(:pv, 5) }
try { I.new.public_send(:pv, 5) }

# values of several classes in one place, in a method, in a loop
[K.new, I.new, J.new, P.new, S.new].each { |o| try { o.pv } }
def tail(o) = o.pv
try { tail(K.new) }
try { tail(I.new) }
3.times { |i| try { (i.odd? ? K.new : I.new).pv } }

# a receiver that may be nil
x = ARGV.size > 5 ? K.new : nil
y = ARGV.size > 5 ? I.new : nil
z = ARGV.size > 5 ? 1 : I.new
w = ARGV.size > 5 ? I.new : K.new
try { x.pv }
try { y.pv }
try { z.pv }
try { w.pv }

# builtin values reach no method_missing of the program's
[1, 2.5, "s", :s, [1], { a: 1 }, nil, true, 1..2, Object.new].each { |v| try { v.pv } }
try { 3.pv }

# a call made as the receiver of another
class R; def itself2 = self; end
class T; def method_missing(n, *a) = [:tmm, n]; def r = R.new; end
try { T.new.r.pv }
try { R.new.itself2.pv }

# a public top-level def runs on any receiver
def pub = :pub
public :pub
try { K.new.pub }
try { 1.pub }
try { nil.pub }

# a method_missing that is only its super takes BasicObject's error: the private-method one
class SU; def method_missing(n, *a) = super; end
try { SU.new.pv }
try { [1] }
try { SU.new.pv }

# a def under a condition that did not hold is no method yet: undefined, even where some class has a method_missing
if ARGV.size > 3
  def pw = :w
end
try { nil.pw }
try { K.new.pw }

# a method_missing the class test cannot name: a singleton's, an extended module's, an anonymous class's
module Mx; def method_missing(n, *a) = [:ext, n]; end
class Ext; end
class Sing; end
class MMc; def method_missing(n, *a) = [:mm, n]; end
s = Sing.new
def s.method_missing(n, *a) = [:single, n]
try { s.pv }
e = Ext.new
e.extend(Mx)
try { e.pv }
try { Class.new(MMc).new.pv }
try { Class.new { def method_missing(n, *a) = [:anon, n] }.new.pv }

# a visibility word for the name in the hook's class: the hook answers, as for any private call
def pq = :top
class Pk
  private :pq
  def method_missing(n, *a) = [:mm, n]
end
class Pk2
  protected :pq
  def method_missing(n, *a) = [:mm, n]
end
try { Pk.new.pq }
try { Pk2.new.pq }

# a hook is only its super when binding its parameters has no effect and cannot fail; one that requires more
# than the name raises ArgumentError before its super is reached
def pz = :top
class Hb1; def method_missing(n, *a, &b) = super; end
class Hb2; def method_missing(n, required) = super; end
class Hb3; def method_missing(n, a, *r) = super; end
class Hb4; def method_missing(n, *r, a) = super; end
def bind_try
  p yield
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
bind_try { Hb1.new.pz }
bind_try { Hb2.new.pz }
bind_try { Hb3.new.pz }
bind_try { Hb4.new.pz }
