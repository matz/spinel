# A literal send of a definer on main (`send(:define_singleton_method, :new)`)
# defines on main's singleton only, so a class body in a lambda that defines
# the name on a class is that body's version all the same: a call before the
# lambda runs reaches the class's earlier method, a call after it the new one.
# A send on a class keeps the name's bodies in their form on that class's
# chain only: an unrelated class's lambda body is a version of its own.
D = Struct.new(:a) do
  def self.make(v) = new(v)
end
l = -> { class D; def self.new(*a) = [:c, *a]; end; nil }
send(:define_singleton_method, :new) { 1 } if ARGV.size > 99
p D.make(1)
l.call
p D.make(1)

E = Struct.new(:a)
l = -> { class E; def self.mk = :mk; end; nil }
send(:define_singleton_method, :mk) { 1 } if ARGV.size > 99
def cap = E.method(:mk)
p((E.method(:mk) rescue $!.class))
l.call
p E.method(:mk).call, cap.call

class K
  send(:define_method, :m) { :sent }
end
class J
end
l = -> { class J; def m = :lam; end; nil }
p K.new.m, (J.new.m rescue $!.class)
l.call
p K.new.m, J.new.m, J.new.respond_to?(:m)

class S
  send(:define_method, :s) { :sent }
end
l = -> { class S; def self.s = :lam; end; nil }
p S.new.s, (S.s rescue $!.class), S.respond_to?(:s)
l.call
p S.new.s, S.s, S.respond_to?(:s)

class U
  send(:define_method, :mk) { :u } if ARGV.size > 99
  send(:define_singleton_method, :mk) { :us } if ARGV.size > 99
end
class V; end
l = -> { class V; def mk = :v; end; class V; def self.mk = :vs; end; nil }
p((V.new.mk rescue :none), (V.mk rescue :none))
l.call
p V.new.mk, V.mk
