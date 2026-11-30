# A respond_to? behind a class body's include or prepend that may not run,
# in a program with a method_missing: respond_to? does not ask method_missing,
# so it answers whether the mixin ran.
module M; def hi = :m; end
class K
  include M if ARGV.size > 3
end
class J
  include M if ARGV.empty?
end
class A < K; end
class B < J; end
class K; def method_missing(n, *a) = n == :hi ? :mmk : super; end
class J; def method_missing(n, *a) = n == :hi ? :mmj : super; end
def show(t, &b) = p([t, (b.call rescue [$!.class])])
def rd(o)
  show(:rt) { o.respond_to?(:hi) }
  show(:rtp) { o.respond_to?(:hi, true) }
  show(:dfn) { defined?(o.hi) }
  show(:call) { o.hi }
end
rd(K.new)
rd(A.new)
rd(J.new)
rd(B.new)
rd([K.new, A.new, J.new, B.new][ARGV.size % 4])
x = ARGV.size > 9 ? nil : A.new
show(:nrt) { x&.respond_to?(:hi) }
