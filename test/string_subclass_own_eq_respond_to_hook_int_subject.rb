# A respond_to? of a program class answers only for its objects: an Integer
# or Symbol subject has no to_str, so a String subclass matcher does not match.
class Foo
  def respond_to?(n, p = false) = n == :zz || super
end
class SS < String
  def ==(o) = true
end
s = SS.new("q")
i = 3
y = :q
p((case i when s then 1 else 0 end))
p((case y when s then 1 else 0 end))
p Foo.new.respond_to?(:zz)
