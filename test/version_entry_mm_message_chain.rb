# BasicObject's method_missing, reached through a program hook's super for a
# private or protected method defined under a run-time condition, says
# "private method ... called" (or "protected method") once the def ran and
# "undefined method" before: for a def of a module the class includes or
# prepends through another module, of a subclass, of a module only a
# subclass includes, of a namespaced subclass, and of a class a constant
# names; a module a condition that did not hold includes stays out of it.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
$off = !$on

def t
  p yield
rescue NoMethodError => e
  p e.message
end

class Z; def h = 0; def q = 0; def u = 0; end
module M
  private def h = 1 if $on
  private def q = 2 if $on
  private def u = 3 if $off
end
module N; include M; end
module P; private def u = 4 if $on; end
class K; def method_missing(n, *a) = n == :zz ? :mm : super; end
class L < K; include M; end
class R < K; prepend N; end
class S < K; private def h = 5 if $on; end
class T < S; include P if $off; end
module NS
  class U < K; protected def u = 6 if $on; end
end
A = Class.new(K) { private def q = 7 if $on }

[K.new, L.new, R.new, S.new, T.new, NS::U.new, A.new, nil].each do |o|
  t { o.h }
  t { o.q }
  t { o.u }
end
t { L.new.zz }
x = [L.new, S.new][$on ? 0 : 1]
t { x.h }
t { x.q }
