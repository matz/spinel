# A second mixin of the method name renames the first mixin's copy a second
# time, and the copy's first user name is freed at the second rename. The
# compiler built with AddressSanitizer (make san-check) compiles both shapes.

# two prepends, each in a reopening of the class
module Q1; def j(x) = [:q1, x, super]; end
module Q2; def j(x) = [:q2, x, super]; end
class K; def j(x) = [:k, x]; end
class K; prepend Q2; end
class K; prepend Q1; end
p K.new.j(1)

# an include under a condition, then a second include
module M; def m(x) = [:m, x, super]; end
module M2; def m(x) = [:m2, x, super]; end
class B; def m(x) = [:b, x]; end
class K9 < B; include M if ARGV.size > 3; include M2; end
class K10 < B; include M if ARGV.empty?; include M2; end
p K9.new.m(1), K10.new.m(2)
