# A literal `self.` call of a top-level def is the bare call of it: the def is
# Object's private method, which a bare call and a `self.` call reach alike (a
# `(self).pv` or `other.pv` call does not). With a block, arguments, keywords, a
# subclass's own method of the name, a method_missing on the class, in an
# instance_eval block, nested in its own arguments, in a tail or a block.
def pv(*a, **k) = [:top, a, k]
def ry; yield 1; end
def rb(&b) = b.call(4)
def rq(n) = yield(n)
def try; p yield; rescue NoMethodError, NameError => e; puts e.message; end
class I
  def t = self.pv
  def u = self.ry { |x| x + 1 }
  def v = self.rb { |x| x * 2 }
  def w = self.pv(self.pv)
  def a1 = self.pv(1, 2)
  def a2(*r) = self.pv(*r)
  def a3 = self.pv(k: 1)
  def a4 = self.rq(3, &:succ)
  def a5 = [self.pv, self.pv(1)]
  def a6 = (x = self.pv; x)
  def a7 = self.rq(3) { |z| self.pv(z) }
  def a8 = self.pv.size
end
class L < I; def pv(*a, **k) = [:sub, a, k]; end
class K; def method_missing(n, *a) = [:mm, n, a]; def m1 = self.pv; def m2 = self.pv(1); end
try { true }
[I, L].each { |c| o = c.new; try { o.t }; try { o.u }; try { o.v }; try { o.w }; try { o.a1 }; try { o.a2(5, 6) }; try { o.a3 }; try { o.a4 }; try { o.a5 }; try { o.a6 }; try { o.a7 }; try { o.a8 } }
try { K.new.m1 }
try { K.new.m2 }
try { K.new.instance_eval { self.pv } }
try { K.new.instance_eval { self.pv(1) } }
try { [1] }
try { 1.5 }

# the nested forms, and beside a typed value of another kind
def pw(*a) = [:top, a]
class Nest
  def w = self.pw(self.pw)
  def x = self.pw(1, self.pw(self.pw))
  def blk = [1, 2].map { |q| self.pw(q) }
  def tail = self.pw(self.pw(self.pw))
  def loc; pw = 5; [self.pw, pw]; end
  def priv = (self).pw rescue $!.class
  def sf = self&.pw
end
class NestSub < Nest; def pw(*a) = [:sub, a]; end
[Nest, NestSub].each { |c| o = c.new; try { o.w }; try { o.x }; try { o.blk }; try { o.tail }; try { o.loc }; try { o.priv }; try { o.sf } }
try { self.pw }
try { self.pw(1) }
try { true }
try { [1] }
try { 1.5 }
try { (ARGV.size > 5 ? 1 : "s") }
try { K.new.instance_eval { self.pv } }

# the bare form is not the call where a builtin above the class answers first, an accessor below does, or the name is undefined
def size = :top_size
def sum = :top_sum
class MyA < Array
  def bare = size
  def sm = self.sum
  def sz = self.size
end
class Ac; def go = self.pv; end
class Ac2 < Ac
  attr_reader :pv
  def initialize = @pv = :attr
end
class Un
  undef_method :pv
  def go = self.pv
end
try { MyA.new([4, 5]).bare }
try { MyA.new([4, 5]).sm }
try { MyA.new([4, 5]).sz }
try { Ac2.new.go }
try { Un.new.go }
