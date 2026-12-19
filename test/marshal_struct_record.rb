# Marshal writes a Struct or a Data as CRuby's `S` record, the class and each
# member's name and value, and loads one back: a Data frozen, links and
# cycles kept, instance variables beside the members under `I`.
module Geo
  Point = Struct.new(:x, :y) do
    def dist = (x * x + y * y)
  end
  Span = Data.define(:from, :to)
end
class Tagged < Struct.new(:name, :weight)
  def initialize(*)
    super
    @seen = 0
  end
  def touch = (@seen += 1; self)
  def seen = @seen
end
class Sub < Tagged
  def extra = @extra
  def extra=(v)
    @extra = v
  end
end
Wide = Struct.new(:i, :f, :s, :sym, :b, :n, :arr, :h, :o)
Kw = Struct.new(:a, :b, keyword_init: true)
Empty = Struct.new(:only)
Coord = Data.define(:lat, :lng) do
  def +(o) = with(lat: lat + o.lat)
end
def rt(o)
  d = Marshal.dump(o)
  p d
  r = Marshal.load(d)
  p r, r == o, r.class == o.class, r.frozen?
  r
end
r = rt(Geo::Point.new(3, 4)); p r.dist
rt(Geo::Span.new(Geo::Point.new(0, 0), Geo::Point.new(1, 1)))
t = Tagged.new("t", 2.5).touch.touch
r = rt(t); p r.seen
s = Sub.new("s", 1); s.extra = [1, :two]; s.touch
r = rt(s); p r.seen, r.extra
rt(Wide.new(1, 2.5, "str", :sym, true, nil, [1, [2]], { k: 1 }, Geo::Point.new(9, 8)))
rt(Wide.new)
rt(Kw.new(a: 1, b: "b"))
c = rt(Coord.new(lat: 1.5, lng: 2)); p((c + c).lat)
rt(Coord.new(1, 2))
a = [Geo::Point.new(1, 2)]; a << a[0]; a << a
d = Marshal.dump(a); p d
r = Marshal.load(d); p r[0].equal?(r[1]), r[2].equal?(r), r[0]
h = { Geo::Point.new(1, 1) => Coord.new(lat: 0, lng: 0) }
rt(h)
big = Wide.new(2**40, -1.0 / 3, "é", :"with space", false)
rt(big)

# a link to a String two members share, and to the record itself
P = Struct.new(:x, :y)
s = "shared"
rt(P.new(s, s))
pp = P.new(1, nil)
pp.y = pp
d = Marshal.dump(pp)
p d
back = Marshal.load(d)
p back.y.equal?(back), back.x

# a record CRuby wrote, and records whose members are not the class's
p Marshal.load("\x04\bS:\x06P\a:\x06xi\x06:\x06yi\a")
["\x04\bS:\x06P\a:\x06qi\x06:\x06yi\a", "\x04\bS:\x06P\x06:\x06xi\x06",
 "\x04\bS:\x06P\b:\x06xi\x06:\x06yi\a:\x06zi\b", "\x04\bS:\x06P\a:\x06yi\x06:\x06xi\a"].each do |bytes|
  begin
    p Marshal.load(bytes)
  rescue TypeError => e
    p [e.class, e.message]
  end
end

# an `S` record that names a class that is no Struct
class Plain
  def initialize = @x = 1
  attr_reader :x
end
p Marshal.load(Marshal.dump(Plain.new)).x
begin
  Marshal.load("\x04\bS:\nPlain\x06:\x06xi\x06")
rescue TypeError => e
  p [e.class, e.message]
end
