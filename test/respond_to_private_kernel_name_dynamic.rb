# respond_to? on a value typed at run time is false for a to_s or
# inspect that is private in its class, and true with include_all
class Priv
  private
  def to_s = "secret"
  def inspect = "hidden"
end
class Sub < Priv
end
class Pub
  def to_s = "x"
end
class Back < Priv
  public :to_s
end
def chk(t, m) = t.respond_to?(m)
def all(t, m) = t.respond_to?(m, true)
[Priv.new, Sub.new, Pub.new, Back.new, 3, "s", nil, [1], Object.new].each do |o|
  p [chk(o, :to_s), chk(o, :inspect), all(o, :to_s), all(o, :inspect), chk(o, :hash)]
end
