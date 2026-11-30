# A bare call behind a class body's include that did not run, on a subclass
# whose method_missing a later reopening defines: before that reopening runs,
# the call raises its own NameError for the subclass; a method_missing that the
# body making its class defines answers, even past earlier calls. With no
# mixin, a bare call the split runs before such a reopening raises too.
def show(&b) = p((b.call rescue [$!.class, $!.message]))
module P; def lo = :p; end
class K
  include P if ARGV.size > 3
  def pbare = lo
end
class Y < K; end
class Z < K; def method_missing(n, *a) = n == :lo ? [:early, n] : super; end
show { Y.new.pbare }
show { Z.new.pbare }
show { K.new.pbare }
class W < K; def method_missing(n, *a) = n == :lo ? [:w, n] : super; end
show { W.new.pbare }
class K2
  def pbare = lo
  def two = [(lo rescue $!.class), 1]
end
class Y2 < K2; end
p((Y2.new.pbare rescue $!.class))
p Y2.new.two
class Y2; def method_missing(n, *a) = n == :lo ? :late : super; end
class Y; def method_missing(n, *a) = n == :lo ? [:late, n] : super; end
