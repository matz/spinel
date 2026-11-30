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
# Every class the value may hold has such a mixin, and it may hold nil too:
# where the run holds nil, the list is nil's NoMethodError, as in CRuby
class C; def c = 1; include M if ARGV.size > 3; end
v = [B, C, nil][ARGV.size + 2]
p((v.instance_methods.include?(:m2) rescue $!.message))
p((v.public_instance_methods.size rescue $!.message))
