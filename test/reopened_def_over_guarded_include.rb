# A def in a later body of a class whose superclass has the method from an
# include that may not have run, or that a reopening runs: the calls ahead of
# the def reach the module's method.
module N
  def go = 1
end
YES = ARGV.empty?
NO = ARGV.size > 5

class P1; include N if YES; end
class C1 < P1; def inner = go; def by_self = self.go; end
o = C1.new
p o.go, o.inner, o.by_self, o.send(:go)
class C1; def go = super + 10; end
p o.go, o.inner, o.by_self, o.send(:go)

# an include in a reopening of the superclass
class P2; end
class P2; include N; end
class C2 < P2; def inner = go; end
o = C2.new
p o.go, o.inner
class C2; def go = 10; end
p o.go, o.inner

# an include that did not run, with a method behind it, and a class below
class Base; def go = 0; end
class P3 < Base; include N if NO; end
class C3 < P3; def inner = go; end
class S3 < C3; def outer = go; end
o = C3.new
s = S3.new
p o.go, o.inner, s.go, s.inner, s.outer
class C3; def go = super + 10; end
p o.go, o.inner, s.go, s.inner, s.outer
class S3; def go = super + 100; end
p o.go, o.inner, s.go, s.inner, s.outer

# on receivers of several classes
class P4; include N if YES; def me = self.go; end
class C4 < P4; end
class D4 < P4; end
all = [C4.new, D4.new, P4.new]
p all.map { |x| x.go }, all.map { |x| x.me }, all.map(&:go)
class C4; def go = 10; end
p all.map { |x| x.go }, all.map { |x| x.me }, all.map(&:go)
