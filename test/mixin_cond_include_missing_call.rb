# A call behind a class body's include or prepend that did not run, of a
# name nothing else answers, raises the call's own error: NameError for a
# bare call, NoMethodError for one with parentheses or a receiver, and a
# subclass's own method_missing where it has one.
module M; def hi = :m; end
module P; def lo = :p; end
class K
  include M if ARGV.size > 3
  prepend P if ARGV.size > 3
  def bare = hi
  def parens = hi()
  def selfd = self.hi
  def pbare = lo
  def pselfd = self.lo
  def blk = hi { 1 }
end
class S < K; end
class T < K; def method_missing(n, *a) = [:mm, n]; end
class B < K; def method_missing(n, *a, &b) = [:mm, n, b ? b.call : nil]; end
class Y < K; def method_missing(n, *a, &b) = n == :hi ? [:y, b&.call, self.class] : super; end
class Y2 < Y; end
class L < K; end
def make_missing = L.class_eval { def method_missing(n, *a) = [:late, n] }
class Later
  def bare = hi
  def selfd = self.hi
end
def show(o, m)
  r = o.public_send(m)
  p r
rescue NameError => e
  p [e.class, e.name, e.message]
end
k = K.new
%i[bare parens selfd pbare pselfd].each { |m| show(k, m) }
show(S.new, :bare)
show(T.new, :bare)
show(T.new, :selfd)
show(B.new, :blk)
show(B.new, :bare)
show(K.new, :blk)
show(Y.new, :blk)
show(Y2.new, :blk)
show(Y2.new, :selfd)
make_missing
show(L.new, :bare)
l = Later.new
show(l, :bare)
show(l, :selfd)
class Later; include M; end
show(l, :bare)
show(l, :selfd)
