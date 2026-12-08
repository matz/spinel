# +@, -@ and dedup on a String subclass instance return its class
class Buf < String
  attr_accessor :tag
end
class Tail < Buf
end

b = Buf.new("foo")
b.tag = :t
d = -b
p d.class, d.frozen?, d, d.tag
p d.equal?(b), b.frozen?
p (+b).class, (+b).equal?(b)
u = +b
u << "!"
p b, u.tag

f = Buf.new("x").freeze
p (+f).class, (+f).frozen?, (+f).equal?(f)
p (-f).class, (-f).equal?(f)
p f.dedup.equal?(f), b.dedup.class, b.dedup.frozen?
g = +f
g << "y"
p g, f
f2 = Buf.new("z")
f2.tag = :kept
f2.freeze
p (+f2).tag, (-f2).tag, f2.dup.tag, f2.clone.tag

t = Tail.new("tail")
p (-t).class, (+t).class, (+t).equal?(t)
t.freeze
p (-t).equal?(t), (+t).class, (+t).frozen?

class Neg < String
  def -@ = "neg"
  def +@ = "pos"
end
n = Neg.new("n")
p -n, +n
-b
+b
p b

class Safe < String
  def -@ = super
  def +@ = super
end
s = Safe.new("x")
p (-s).class, (-s).frozen?, (+s).equal?(s), (+s.freeze).class
