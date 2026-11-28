# A construction that may run before any of a class's initialize versions
# is made runs the initialize the lookup finds past them: BasicObject's,
# which takes no argument (nil for none, ArgumentError for any, counted at
# run time for a splat), or an exception class's builtin one, which super
# reaches.
class K; attr_reader :v; end
f = -> { [(K.new.v rescue $!.message), (K.new(2).v rescue $!.message)] }
s = ->(a) { (K.new(*a).v rescue $!.message) }
p f.(), s.([]), s.([1])
class K; def initialize(x) = @v = x; end
p f.(), s.([]), s.([1])
class K; def initialize(x) = @v = x * 7; end
p f.(), s.([]), s.([1])

class E < StandardError; end
g = -> { [E.new("x").message, (raise E, "y" rescue $!.message), (raise E rescue $!.message)] }
p g.()
class E; def initialize(m = "a") = super("1" + m); end
p g.()
class E; def initialize(m = "z") = super("2" + m); end
p g.()
