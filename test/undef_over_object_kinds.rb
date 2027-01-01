# An undef of Object's method in a subclass of a Struct, an exception, an Array and a Hash, under a condition, and of
# a method of the top level's, of Kernel and of a module Object includes.
def t = (yield rescue "#{$!.class}: #{$!.message}")
class Object; def foo = 4; def to_s = "obj"; def ==(o) = true; end
class C2; undef to_s, ==; def initialize; @a = 1; end; end
class M < Struct.new(:a); undef foo; end
class R < StandardError; undef foo; end
class A < Array; undef foo; end
class H < Hash; undef foo; end
class N < BasicObject; end
p t { M.new(1).foo }, t { R.new("x").foo }, t { A.new.foo }, t { H.new.foo }, t { N.new.foo }
[M.new(1), R.new("x"), A.new, H.new, 2].each { |v| p t { v.foo } }
p t { C2.new.to_s }, t { C2.new == 1 }, t { Object.new.to_s }
if ARGV.empty?
  class Z; undef foo; end
else
  class Z; end
end
p t { Z.new.foo }
# a method of the top level's, of Kernel and of a module Object includes
def top1 = 11
module Kernel; def kern1 = 12; end
module Inc; def inc1 = 13; end
class Object; include Inc; public :top1; end
class T1; undef top1, kern1, inc1; end
class T2; end
[T1.new, T2.new].each { |v| p t { v.top1 }, t { v.kern1 }, t { v.inc1 } }
p t { T1.new.top1 }, t { T1.new.kern1 }, t { T1.new.inc1 }
p T1.method_defined?(:inc1), T2.method_defined?(:inc1), T1.new.respond_to?(:kern1), T2.new.respond_to?(:kern1)
# one method body's call before the undef, which counts its arguments there, and after it
def top2 = 21
public :top2
class T3; end
def ask(*a) = t { T3.new.top2(*a) }
def ask1 = t { T3.new.top2(1) }
p ask, ask(1), ask1
class T3; undef_method :top2; end
p ask, ask(1), ask1
