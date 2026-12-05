# A construction before any of a class's initialize definitions runs what
# the lookup finds past them all, as the farthest definition's own super
# reaches it: BasicObject's for a BasicObject subclass, the builtin
# exception's for a subclass of an exception class whose definitions are
# its parent's (or its parent's and its own), and a Data class's own.
class B < BasicObject; def v = @v; end
f = -> { [(B.new.v rescue $!.message), (B.new(1).v rescue $!.message), (B.new(*[1]).v rescue $!.message)] }
p f.()
class B; def initialize(a = 2) = @v = a; end
p f.()
class B; def initialize(a = 3) = @v = a * 10; end
p f.()

class E < StandardError; end
class F < E; end
g = -> { [(raise F rescue $!.message), F.new("a").message, (raise F, "b" rescue $!.message)] }
p g.()
class E; def initialize(m = "p") = super("E" + m); end
p g.()
class E; def initialize(m = "s") = super("S" + m); end
p g.()
class F; def initialize(m = "q") = super("F" + m); end
p g.()

class E2 < StandardError; end
class F2 < E2; end
h = -> { [(raise F2, "a" rescue $!.message), F2.new("b").message] }
p h.()
class E2; def initialize(m) = super("E" + m); end
p h.()
class E2; def initialize(m) = super("S" + m); end
p h.()

class D < Data.define(:a); end
d = -> { [(D.new(1).a rescue $!.message), (D.new(a: 2).a rescue $!.message)] }
p d.()
class D; def initialize(a: 0) = super(a: a * 2); end
p d.()
class D; def initialize(a: 0) = super(a: a * 3); end
p d.()
