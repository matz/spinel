# A visibility word in a method body (`hide`) has no cell the run writes.
# Where it may have run, a call on another receiver of a top-level def
# that reads self keeps the static answer; a def that ignores self runs
# as its own call does, by the visibility the def has, here public. `hide`
# is never called, so every call below runs the def.
def hide = private(:pv)
def g(o) = [(o.pv(1) rescue $!.message), (o.public_send(:pv, 2) rescue $!.message), o.respond_to?(:pv), o.send(:pv, 3)]
public def pv(x) = [:pv, x]
p g(3), g("s")
class K; def go(o) = (o.pv(4) rescue $!.message); end
p K.new.go(5)
class MM; def method_missing(n, *a) = [:mm, n, a]; end
def tq = yield
def h(o) = tq { o.pv(6) }
p h(MM.new), h(7)
