# A class value's method list where only a class the value does not hold
# has a mixin that may not have run: the held class's list is settled, so
# the list is told, as in CRuby.
module M; def m2 = 2; end
class A; def a = 1; end
class B; def b = 1; include M if ARGV.size > 3; end
k = [A, B][0]
p k.instance_methods(false).sort, k.instance_methods.include?(:a)
k = [A, B][ARGV.size]
p k.name, k.public_instance_methods(false).sort
