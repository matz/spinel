# A bare call made in another class before a method_missing is reopened
# does not stand for this class's bare calls: Y's hook answers K#pbare's `lo`.
module P; def lo = :p; end
class K
  include P if ARGV.size > 3
  def pbare = lo
end
class Other; def x = lo; end
p((Other.new.x rescue $!.class))
class Y < K; end
y = Y.new
class Y; def method_missing(n, *a) = n == :lo ? [:late, n] : super; end
p((Y.new.pbare rescue [$!.class, $!.message]))
p((y.pbare rescue [$!.class, $!.message]))
