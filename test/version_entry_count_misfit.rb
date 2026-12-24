# A call of a method defined under a condition only the run time decides,
# at a count its definition does not take: ArgumentError where the
# definition ran, as CRuby finds the method before it counts the
# arguments, and NoMethodError where it did not; never the method run with
# a missing argument filled in or an extra one dropped. Another class's
# method of the name keeps the definitions apart from the conditional
# lowering, so each is a version of its class's history; a variable-like
# call of a lowered one raises NameError where it did not run, and a
# superclass's method that answers where it did not run counts too.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class Zz; def duo(*) = 0; def tri(*) = 0; end
class D; end
class E; end
if $on
  class D; def duo(a, b) = [a, b]; end
end
unless $on
  class E; def duo(a, b) = [a, b]; end
end
class D
  def tri(a, b = 2) = [a, b] if $on
end
class V
  def one(a) = a if $on
  def none(a) = a unless $on
  def g = one
  def h = none
end
class Base; def w(a) = [:base, a]; end
class Sub < Base
  def w(a) = [:sub, a] unless $on
end
def show
  p yield
rescue ArgumentError, NameError => e
  p [e.class, e.message.sub(/ for .*/, "")]
end
show { D.new.duo(1) }
show { D.new.duo(1, 2, 3) }
show { D.new.duo(1, 2) }
show { E.new.duo(1) }
show { E.new.duo(1, 2, 3) }
show { D.new.tri }
show { D.new.tri(1, 2, 3) }
show { D.new.tri(1) }
show { x = D.new.duo(5) rescue :rescued; x }
show { D.new.duo(*[1]) }
show { D.new.duo(*[1, 2]) }
show { V.new.g }
show { V.new.h }
show { Sub.new.w(1, 2) }
show { Sub.new.w }
show { Sub.new.send(:w, 1, 2) }
show { Sub.new.w(5) }
