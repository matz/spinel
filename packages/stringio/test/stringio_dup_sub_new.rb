require "stringio"
# a StringIO subclass with no initialize has a stream however it is constructed
class A < StringIO
  def self.cap; io = new; yield io; io.string; end
  def self.o0 = new
  def self.tapped = new.tap { }
  def self.mk(*a) = new(*a)
  def self.kw(*a, **k) = new(*a, **k)
  def self.fwd(...) = new(...)
  def self.one(x) = new(x)
  def self.blk = new { }
  def again = self.class.new
end
class B < A; end
p A.cap { |i| i << "a" }, B.cap { |i| i << "b" }
p A.o0.string, B.o0.class, A.tapped.string, B.tapped.string
p A.mk.string, B.mk.string, A.kw.string, B.kw.string, A.fwd.string, A.blk.string
p A.one(+"x").string, B.one(+"y").string, B.new.again.class, A.new.again.string
p A.new.string, A.new { }.string, B.new(+"r", "r").closed_write?
p [A, B].map { |k| k.new.string }
k = B
p k.new.string
a = B.o0; a << "d"; p a.dup.string, a.class

# a splat picks the constructor by the count at run time
class C < StringIO
  def self.of(*a) = new(*a)
  def self.pre(x, *a) = new(x, *a)
end
class D < C; end
p C.of.string, C.of(+"abc").string, D.of(+"q").read, D.of.class, C.of(nil).class
p C.of(+"a", "r").closed_write?, D.of(+"a", "w").closed_read?, C.pre(+"z").string, C.pre(+"z", "r").closed_write?
