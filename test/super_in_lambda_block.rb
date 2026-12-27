# a `super()` in a lambda or proc of a def passes the def's block, as one written there does
class A
  def me = block_given? ? "given" : "none"
  def yl = block_given? ? yield : :no
  def ar(x) = block_given? ? [:b, x, yield] : [:n, x]
  def self.cm = block_given? ? "given" : "none"
end
module M
  def mm = block_given? ? "given" : "none"
end

class B < A
  include M
  def me = -> { super() }.call
  def yl
    l = lambda { super() }
    l.call
  end
  def ar(x)
    pr = proc { super(x) }
    [pr.call, -> { -> { super(x) }.call }.call, Proc.new { super(x) }.call]
  end
  def mm = -> { super() }.call
  def self.cm = -> { super() }.call
end
p B.new.me, B.new.me { 1 }, B.new.yl, B.new.yl { 2 }
p B.new.ar(1), B.new.ar(2) { 3 }
p B.new.mm, B.new.mm { 1 }, B.cm, B.cm { 1 }
b = nil
p B.new.me(&b), B.new.yl(&-> { 4 })

# the lambda leaves the def and runs later; a bare super in a def without parameters
class C < A
  def me = -> { super }
  def yl = proc { super() }
end
l = C.new.me { 1 }
pr = C.new.yl { :kept }
p l.call, pr.call, C.new.me.call

# a def that names its block, takes `&`, or writes the name; super(&nil) and a super with its own block
class D < A
  def me(&blk) = -> { super() }.call
  def yl(&) = -> { super() }.call
end
p D.new.me, D.new.me { 1 }, D.new.yl { 5 }
class E < A
  def me(&blk)
    blk = nil
    -> { super() }.call
  end
  def yl = -> { [super(&nil), super() { :own }] }.call
end
p E.new.me { 1 }, E.new.yl { 6 }

# block_given? and yield beside it; next, break and return in the block; an iterator's block is as before
class F < A
  def me
    return :none unless block_given?
    a = yield
    l = -> { next super() }
    [a, block_given?, l.call]
  end
  def yl
    pr = -> { return super() }
    v = pr.call
    [1].each { v = [v, super()] }
    w = [1, 2].map { break super() }
    [v, w]
  end
end
p F.new.me, F.new.me { 7 }, F.new.yl { 8 }

class G
  def method_missing(n, *a) = block_given? ? [n, yield] : [n]
  def respond_to_missing?(n, q = false) = true
end
class H < G
  def method_missing(n, *a) = -> { super(n, *a) }.call
end
p H.new.zz, H.new.zz { 9 }

# a bare super with parameters, a def that yields besides, and a lambda called more than once
class I < A
  def ar(x) = -> { super }.call
  def me
    return :none unless block_given?
    a = yield
    l = -> { super() }
    [a, l.call]
  end
  def yl
    l = -> { super() }
    [l.call, [1, 2].map { l.call }]
  end
end
p I.new.ar(1), I.new.ar(2) { 3 }, I.new.me, I.new.me { 7 }
o = I.new
p (1..2).map { |i| o.yl { i * 10 } }

# in a define_singleton_method body the lambda's super keeps passing no block of the method's
class DsA0; def self.me(x = 0) = block_given? ? [x, yield, :top] : [x, :topn]; end
class DsA < DsA0; def self.me(x = 0, &b) = super(x, &b); end
class DsB < DsA
  define_singleton_method(:me) do
    l = -> { super() }
    l.call
  end
end
p DsB.me { 5 }
