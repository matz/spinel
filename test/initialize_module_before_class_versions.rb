# A `new` that runs before a class's own initialize definitions runs the
# initialize of a module the class includes, the one the lookup finds
# behind them; once a definition runs, `new` runs it. With the class
# definitions taking optional or required parameters, every argument count,
# and a splat.
module M; def initialize(*a) = @v = [:m, a]; end
class K; include M; attr_reader :v; end
f = -> { [K.new.v, K.new(1).v, K.new(*[1, 2]).v] }
p f.()
class K; def initialize(a = 0) = @v = [:k, a]; end
p((f.() rescue $!.message))
class K; def initialize(a = 5) = @v = [:k2, a]; end
p((f.() rescue $!.message))

module N; def initialize(*a) = @v = [:n, a]; end
class R; include N; attr_reader :v; end
g = -> { (R.new(1).v rescue $!.message) }
p g.()
class R; def initialize(a) = @v = [:r, a]; end
p g.()
class R; def initialize(a) = @v = [:r2, a]; end
p g.()
