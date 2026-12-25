# super() in a define_method body passes no block on, where a def's passes its own.
class A
  def me = block_given? ? "block" : "none"
  def yl = block_given? ? yield : :no
  def ar(x) = block_given? ? [:b, x] : [:n, x]
  def self.cm = block_given? ? "block" : "none"
end
class B < A
  define_method(:me) do super() end
  define_method(:yl) { super() }
  define_method(:ar) { |x| super(x) }
  define_singleton_method(:cm) { super() }
end
p B.new.me { 1 }, B.new.me
p B.new.yl { 2 }, B.new.yl
p B.new.ar(1) { 3 }, B.new.ar(4)
p B.cm { 5 }

class C < A
  [:me, :yl].each { |n| define_method(n) { super() } }
  define_method(:ar) { |x| [x].map { |v| super(v) }.first }
end
p C.new.me { 1 }, C.new.yl { 2 }, C.new.ar(6) { 3 }

# a block the body names or writes is still passed on
class D < A
  define_method(:me) { |&blk| super(&blk) }
  define_method(:yl) { super() { :own } }
end
p D.new.me { 1 }, D.new.me, D.new.yl { 2 }

# a def passes its block on, as before
class E < A
  def me = super()
end
p E.new.me { 1 }

# a define_method inside a def passes the def's block on in CRuby; its body is compiled as written
class F < A
  def self.setup
    define_method(:me) { super() }
  end
  setup { 99 }
end
p F.new.me { 5 }

# another class's method of the same name, called with a block, above and below the define_method
class G
  def plain = "plain"
  def amp(&b) = b ? b.call : "none"
  def via = helper
  def helper = block_given?
end
class G2 < G
end
class Above
  def plain(&b) = b ? b.call : :no
  def amp = yield
end
class H < G2
  def x = :x
  define_method(:via) { super() }
  def self.make
    define_method(:plain) { l = -> { super() }; l.call }
    define_method(:amp) { |a = 0| l = lambda { super() }; l.call }
  end
  make
end
class Below
  def plain(&b) = b.call
  def amp(&b) = [1].map(&b)
  def via = yield
end
def one = 1
none = nil
blk = -> { "blk" }
p Above.new.plain(&blk), Above.new.amp { 1 }, Below.new.via { 2 }
p Below.new.plain(&blk), Below.new.amp(&:succ), Below.new.plain(&method(:one))
p H.new.plain, H.new.plain(&none), H.new.plain(&blk), H.new.plain(&:x), H.new.plain(&method(:one))
p H.new.plain { 3 }, H.new.amp, H.new.amp(&none), H.new.via { 4 }
p H.new.send(:plain, &blk), H.new.public_send(:amp) { 5 }

# a lambda or a proc of the body captures the block's parameters
class Args
  def me(*a, **k) = [a, k, block_given?]
end
class LamOpt < Args
  define_method(:me) { |a = 2| -> { super(a) }.call }
end
p LamOpt.new.me, LamOpt.new.me(1)
class LamSplat < Args
  define_method(:me) { |*a| -> { super(*a) }.call }
end
p LamSplat.new.me(1, 2)
class LamKw < Args
  define_method(:me) { |a, k: 3| -> { super(a, k: k) }.call }
end
p LamKw.new.me(1), LamKw.new.me(1, k: 4)
class LamNest < Args
  define_method(:me) { |a| -> { -> { super(a) }.call }.call }
end
p LamNest.new.me(1)
class LamPr < Args
  define_method(:me) { |a, b| proc { super(a, b) }.call }
end
p LamPr.new.me(1, "s")
class LamEa < Args
  define_method(:me) { |a| r = nil; [5, 6].each { |i| r = -> { super(a, i) }.call }; r }
end
p LamEa.new.me(1)
class LamLoc < Args
  define_method(:me) { |a| x = a * 10; -> { super(x, a) }.call }
end
p LamLoc.new.me(1)
class LamOpt2 < Args
  define_method(:me) { |a, b = a, *c, d| -> { a += 1; super(a, b, c, d) }.call + [a] }
end
p LamOpt2.new.me(1, 2), LamOpt2.new.me(1, 2, 3, 4)
class LamSg
  define_singleton_method(:me) { |a| -> { a + 1 }.call }
end
p LamSg.me(1)
