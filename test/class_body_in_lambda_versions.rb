# The definer forms of a class or module body in a lambda, a Proc or an exit
# handler (alias_method, undef_method, remove_method, attr_accessor,
# define_method, a bare private or module_function, a visibility word after
# an alias) change their class once the block has run, and not before.
class AlA
  def a = :a
end
ala = AlA.new
pr = Proc.new { class AlA; alias_method :b, :a; end; nil }
p ala.respond_to?(:b), (ala.b rescue $!.class)
pr.call
p ala.respond_to?(:b), ala.b, AlA.instance_method(:b).name

class UnA
  def a = :a
end
una = UnA.new
pr = Proc.new { class UnA; undef_method :a; end; nil }
p una.a, una.respond_to?(:a)
pr.call
p una.respond_to?(:a), (una.a rescue $!.class), UnA.method_defined?(:a)

class RmA
  def m = :a
end
class RmB < RmA
  def m = :b
end
rmb = RmB.new
l = -> { class RmB; remove_method :m; end; nil }
p rmb.m
l.call
p rmb.m, RmB.instance_methods(false)

class AttrK
end
ak = AttrK.new
l = -> { class AttrK; attr_accessor :v; end; nil }
p ak.respond_to?(:v=), (ak.v rescue $!.class)
l.call
ak.v = 5
p ak.v, AttrK.public_method_defined?(:v=)

class DmK
end
dk = DmK.new
l = -> { class DmK; define_method(:dm) { |x| x * 3 }; end; nil }
p (dk.dm(1) rescue $!.class)
l.call
p dk.dm(2), dk.method(:dm).owner

class SecK
  def p1 = :pub
end
sk = SecK.new
l = -> { class SecK; private; def p1 = :priv; end; nil }
p sk.p1
l.call
p (sk.p1 rescue $!.class), sk.send(:p1), SecK.private_method_defined?(:p1)

module MfM
end
l = -> { module MfM; module_function; def mf = :mf; end; nil }
p MfM.respond_to?(:mf)
l.call
p MfM.mf, MfM.private_method_defined?(:mf)

class AlvK
  def baz = "baz"
end
l = -> { class AlvK; alias_method :bz, :baz; private :baz; end; nil }
p AlvK.new.baz
l.call
p (AlvK.new.baz rescue $!.class), AlvK.new.bz

Sd = Struct.new(:a)
l = -> { class Sd; class << self; attr_accessor :mk; end; end; nil }
p((Sd.method(:mk) rescue $!.class))
l.call
Sd.mk = 3
p Sd.method(:mk).call

class ExA
  def m = :a
end
class ExB < ExA
  def m = :b
end
at_exit { p ExB.new.m }
at_exit { class ExB; remove_method :m; end; nil }
p ExB.new.m
