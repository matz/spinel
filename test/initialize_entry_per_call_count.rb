# A construction runs the initialize version entry of its own argument
# count: each version binds the arguments itself, its defaults among them,
# whether the class is built by value or on the heap, through a `new` on a
# constant, on a Class value or of a subclass, and through a raise.
class H; def initialize(a = 1) = @x = a; def x = @x; end
class G; attr_accessor :x; def initialize(a = 1) = @x = a; end
mk = -> { [H.new.x, H.new(3).x, G.new.x, G.new(3).x] }
p mk.()
class H; def initialize(a = 2) = @x = a * 10; end
class G; def initialize(a = 2) = @x = a * 10; end
p mk.()

# keywords and a splat pass a count only the run time knows
class K; attr_reader :v; def initialize(x, k: 1) = @v = x * k; end
kw = -> { (K.new(2, k: 5).v rescue $!.message) }
sp = ->(a) { (K.new(*a).v rescue $!.message) }
p [kw.(), sp.([3]), sp.([])]
class K; def initialize(x) = @v = -x; end
p [kw.(), sp.([3]), sp.([])]

class P; attr_reader :v; def initialize(a = 1) = @v = a; end
class Q < P; end
J = [P, Q]
sub = -> { [Q.new.v, Q.new(3).v, J[1].new.v, J[0].new(4).v] }
p sub.()
class P; def initialize(a = 2) = @v = a * 10; end
p sub.()

class E < StandardError; def initialize(m = "a") = super("1" + m); end
ex = -> { [(raise E rescue $!.message), (raise E, "b" rescue $!.message), E.new.message, E.new("c").message] }
p ex.()
class E; def initialize(m = "z") = super("2" + m); end
p ex.()
