# spinel: gc-stress
begin
  String.new(1, capacity: (puts :capacity; 4))
rescue => e
  p e.class
end
begin
  String.new(1, encoding: (puts :encoding; "UTF-8"))
rescue => e
  p e.class
end
kw = {bad: 1}
begin
  String.new(1, **kw)
rescue => e
  p e.message
end
begin
  String.new("a", capacity: nil, encoding: nil)
rescue => e
  p e.message
end
s = +"a"
p String.new(s, capacity: (s << "b"; 2))
p String.new("a\0b", encoding: "ASCII-8BIT", capacity: 1).bytes
begin
  String.new("a", (puts :extra; "b"), bad: (puts :option; 1))
rescue => e
  p e.message
end
def with_options(*xs)
  String.new(*xs, capacity: 3)
end
p with_options("abc")
p with_options
begin
  with_options("a", "b")
rescue => e
  p e.message
end
AliasString = String
def via_alias(*xs)
  AliasString.new(*xs, capacity: 4)
end
p via_alias("x")

class StringOption
  def initialize(source)
    @source = source
  end
  def to_int
    @source << "c"
    3
  end
  def to_str
    @source << "e"
    "UTF-8"
  end
end
s = +"s"
p String.new(s, capacity: StringOption.new(s), encoding: StringOption.new(s))

def from_splat(x)
  String.new(*x, capacity: 3)
end
p from_splat("a"), from_splat(nil)
begin
  from_splat(5)
rescue => e
  p e.class
end
