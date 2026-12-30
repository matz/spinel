# A constant that holds a builtin class in each of two bodies: each body's
# name, and a path to it, is its own class.
Ch = String
module A
  Ch = Integer
  def self.is(x) = x.is_a?(Ch)
  def self.of(x) = x.instance_of?(Ch)
  def self.eqq(x) = Ch === x
  def self.sel(x) = (case x when Ch then 1 else 2 end)
  def self.pat(x) = (x in Ch)
  def self.name = Ch.name
end
class B
  Ch = ArgumentError
  def is(x) = x.is_a?(Ch)
  def make = Ch.new("made")
  def res
    raise Ch, "raised"
  rescue Ch => e
    [e.class, e.message]
  end
end
def is(x) = x.is_a?(Ch)
v = ["a", 1][0]
p is("a"), is(1), is(v), is(nil)
p A.is("a"), A.is(1), A.is(v), A.is(nil)
p [A.of(1), A.of("a"), A.eqq(1), A.eqq("a"), A.sel(1), A.sel("a"), A.pat(1), A.pat("a"), A.name]
b = B.new
p b.is(ArgumentError.new("x")), b.is(TypeError.new("x")), b.is(1), b.make, b.res
p "a".is_a?(A::Ch), 1.is_a?(A::Ch), "a".is_a?(::Ch), v.is_a?(A::Ch), v.instance_of?(Ch)
p A::Ch, A::Ch.name, A::Ch.to_s, A::Ch == Integer, A::Ch.equal?(Ch), B::Ch.new("y")
p A::Ch === 1, A::Ch === "a", Ch === "a", ::Ch === v, B::Ch === b.make
p (case 1 when A::Ch then 1 else 2 end), (v in Ch), (v in A::Ch)
x = A::Ch
p x, 1.is_a?(x), [A::Ch, B::Ch, Ch].map(&:name)
begin
  Late::Ch.name
rescue NameError => e
  p e.message
end
module Late
  Ch = Float
end
p Late::Ch.name, 1.5.is_a?(Late::Ch)
