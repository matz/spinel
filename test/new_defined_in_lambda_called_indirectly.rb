# A `def self.new` a lambda makes answers only once the lambda has run, however the lambda is reached: through a
# parameter, another local, a container or a method's value. Where the compiler cannot place the def, the `new` asks
# at run time whether it ran, and the builtin constructor answers before it.
class A; attr_reader :v; def initialize(x = 0) = @v = x; end
la = -> { class A; def self.new(x) = super(x * 3); end }
p A.new(4).v
def run(f) = f.call
run(la)
p A.new(4).v

class B; attr_reader :v; def initialize(x = 0) = @v = x; end
lb = -> { class B; def self.new(x) = super(x * 3); end }
p B.new(4).v
[lb, 1][0].call
p B.new(4).v

class C; attr_reader :v; def initialize(x = 0) = @v = x; end
lc = -> { class C; def self.new(x) = super(x * 3); end }
p C.new(4).v
def id(v) = v
id(lc).call
p C.new(4).v

class D; attr_reader :v; def initialize(x = 0) = @v = x; end
ld = -> { class D; def self.new(x) = super(x * 3); end }
p D.new(4).v
md = ld
md.call
p D.new(4).v

class E; attr_reader :v; def initialize(x = 0) = @v = x; end
le = -> { class E; def self.new(x) = super(x * 3); end }
k = E
h = { go: le }
p k.new(4).v
h[:go].call
p k.new(4).v
p E.new(4).v

# The arguments of a call that runs ahead of the def are the constructor's, not the def's parameters'.
class F; attr_reader :v; def initialize(x) = @v = x; end
lf = -> { class F; def self.new(n) = super(n.to_s); end }
def mf(x) = F.new(x).v
p F.new(1.5).v
p mf(2.5)
run(lf)
p F.new(3).v
p mf(4)

# Two lambdas out of an Array, each with its own `new`; a subclass asks the same flag.
class G
  attr_reader :a, :b
  def initialize(a, b = 2) = (@a = a; @b = b)
end
class G2 < G; end
gs = [-> { class G; def self.new(*r) = super(*r.reverse); end }, -> { def G.new(a) = super(a, a) }]
g = G.new(1, 5)
p [g.a, g.b, G2.new(8).class]
gs.each_with_index do |f, i|
  f.call
  g = G.new(7 + i)
  p [g.a, g.b]
  g = G2.new(9)
  p [g.a, g.b, g.class]
end
p((G.new(1, 2) rescue "arity"))

# A `new` that builds no instance, and keywords passed on.
class H; def initialize = @q = 1; end
lh = -> { class H; def self.new = 42; end }
p H.new.class
[lh].each(&:call)
p H.new

class I
  attr_reader :v, :w
  def initialize(x = 0, w: 1) = (@v = x; @w = w)
end
li = -> { class I; def self.new(x, **kw) = super(x * 3, **kw); end }
def si
  a = I.new(4)
  b = I.new(4, w: 5)
  p [a.v, a.w, b.v, b.w, I.method(:new).call(5).v, I.send(:new, 6).v]
end
si
run(li)
si

# The same flag where a method body makes the def.
class J; attr_reader :v; def initialize(x = 0) = @v = x; end
def setup_j = J.class_eval { def self.new(x) = super(x * 3) }
def mj = J.new(4).v
p mj
setup_j if ARGV.size < 5
p mj
p J.new(4).v
