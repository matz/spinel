# A class body's include that may not run, in a program where an extended
# module's respond_to_missing? answers for one object: respond_to? asks the
# hook only where the extend ran.
module M; def hi = :m; end
class K
  include M if ARGV.size > 3
end
class A < K; end
module R; def respond_to_missing?(n, p = false) = n == :hi || super; def method_missing(n, *a) = n == :hi ? :r : super; end
def show(t, &b) = p([t, (b.call rescue [$!.class])])
def rd(o)
  show(:rt) { o.respond_to?(:hi) }
  show(:rtp) { o.respond_to?(:hi, true) }
  show(:dfn) { defined?(o.hi) }
  show(:call) { o.hi }
end
k = K.new
k.extend(R) if ARGV.size > 1
rd(k); rd(K.new); rd(A.new); rd([K.new, A.new, k][ARGV.size % 3])
show(:lrt) { k.respond_to?(:hi) }
