# A class's own def self.< (or <=) is called on the class a method call or
# a paren gives; a class without its own answers as Module#< does.
class Foo
  def self.<(o) = o > 3
  def self.<=(o) = o >= 3
end
class Bar; end
class Baz < Bar; end
def g = Foo
def h = Baz
p(g < 7)
p(g < 2)
p(g <= 3)
p g.<(7)
p g.send(:<, 7)
k = Foo
p((1; k) < 7)
p(h < Bar)
p(h <= Baz)
p(h < Foo)
p((1; Baz) > Bar)
p(h <=> Bar)
begin
  p(h < 7)
rescue TypeError => e
  p e.message
end
