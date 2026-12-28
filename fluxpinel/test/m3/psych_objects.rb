# YAML of objects: what Psych.dump writes for a value of each class and
# what unsafe_load makes of it, with the tags, ivars, coders and anchors.
require "yaml"
require "bigdecimal"
require "delegate"

Pt = Struct.new(:x, :y)
Co = Data.define(:lat, :lng) { def initialize(lat:, lng: 0) = super(lat: lat, lng: lng) }
class Pn
  attr_accessor :a, :b
  def initialize(a, b) = (@a, @b = a, b)
  def ==(o) = o.class == self.class && [a, b] == [o.a, o.b]
end
class Cd
  attr_reader :got
  def encode_with(c) = c["k"] = [1, :two]
  def init_with(c) = @got = [c.tag, c.type, c.map]
end
class Sc
  attr_reader :got
  def encode_with(c) = c.represent_scalar("!sc", "a: b")
  def init_with(c) = @got = c.scalar
  yaml_tag "!sc"
end
class Sq
  attr_reader :got
  def encode_with(c) = c.represent_seq("!sq", [1, "x"])
  def init_with(c) = @got = c.seq
  yaml_tag "!sq"
end
class Fl
  def encode_with(c)
    c.style = Psych::Nodes::Mapping::FLOW
    c.map = { "a" => [1, { "b" => "x, y" }], "c" => nil, "d" => "" }
  end
end
class Ob; def encode_with(c) = c.represent_object(nil, { "in" => 1 }); end
class Hs < Hash; attr_accessor :z; end
class Ar < Array; attr_accessor :z; end
class St < String; attr_accessor :z; end
class Er < StandardError
  attr_accessor :code
  def initialize(code) = (@code = code; super("code #{code}"))
end
module Mo; class In; end; end

def show(v)
  y = Psych.dump(v)
  puts y
  r = Psych.unsafe_load(y)
  ivars = r.instance_variables.sort unless [Date, Set, Encoding, BigDecimal].any? { |c| r.is_a?(c) }
  puts "=> #{r.class} #{r.is_a?(Pn) ? [r.a, r.b].inspect.gsub(/0x\h+/, "XX") : r.inspect[/\A[^@]*/].gsub(/0x\h+/, "XX")} #{ivars}"
  r
end

t = Time.utc(2024, 1, 2, 3, 4, 5.5r)
[t, t.getlocal("+05:30"), Time.at(0, 7, :nsec).getlocal("-03:00"), [t], Date.new(2024, 2, 29),
 DateTime.new(2024, 1, 2, 3, 4, 5, "+02:00"), DateTime.new(2024, 1, 2), 1..3, "a"..."c", (1..), Pt.new(1, "2"),
 Co.new(lat: 1), String, Mo::In, Mo, Comparable, /a\/b\n#{1}/mix, /x/, 3r / 4, Complex(1, -2), Set[1, "a"],
 BigDecimal("1.25"), BigDecimal("-1e20"), BigDecimal("0"), BigDecimal("NaN"), BigDecimal("123456789012345678901.5"),
 Pn.new(1, Pn.new("x", nil)), Pn.new([], {}), Object.new, Mo::In.new, Encoding::UTF_8, :"", :"a b", "\xFF\x00".b,
 Fl.new, [Fl.new, { "k" => Fl.new }], Ob.new, { [1, 2] => 1, { 1 => 2 } => 3, {} => [], nil => nil, 1.5 => (1..2) },
 Psych::Omap[[["a", 1], [:b, [2]]]], Psych::Set[[["m", nil]]]].each { |v| show(v) }

p show(Cd.new).got
p show(Sc.new).got, show(Sq.new).got
a = Pt.new(1, 2)
a.instance_variable_set(:@extra, "e")
p show(a).instance_variable_get(:@extra)
[Hs, Ar, St].each do |k|
  o = k.new
  o << "text" if k == St
  o.push(1, [2]) if k == Ar
  o["a"] = 1 if k == Hs
  show(o)
  o.z = "ivar"
  p show(o).z
end
show(Hs.new)
e = show(Er.new(3))
p e.message, e.code, e.backtrace
e = begin; raise ArgumentError, "bad"; rescue => x; x; end
y = Psych.unsafe_load(Psych.dump(e))
p y.class, y.message, y.backtrace == e.backtrace

# an object met again is an alias
s = ["s"]
h = { "a" => s, "b" => s, s => Pn.new(s, t), "t" => t }
r = show(h)
p r["a"].equal?(r["b"]), r[["s"]].a.equal?(r["a"])
loop_ = []
loop_ << loop_ << { "l" => loop_ }
puts Psych.dump(loop_)
l = Psych.unsafe_load(Psych.dump(loop_))
p l[0].equal?(l), l[1]["l"].equal?(l)
me = Pn.new(1, nil)
me.b = me
m = Psych.unsafe_load(me.to_yaml)
p m.b.equal?(m)

[Class.new, Module.new, SimpleDelegator.new(1)].each do |v|
  puts Psych.dump(v)
rescue TypeError => e
  puts e.message.sub(/0x\h+/, "XX")
end

class Tagged
  def initialize(tag) = @tag = tag
  def encode_with(c) = c.represent_scalar(@tag, "x")
end
["!foo!bar", "tag:yaml.org,2002:a!b", "tag:example!foo", "!", ""].each do |tag|
  yaml = Psych.dump(Tagged.new(tag))
  p yaml, Psych.unsafe_load(yaml)
rescue RuntimeError => e
  puts e.message
end

# a percent escape of a tag is decoded once
class Lt; def init_with(c) = @got = c.scalar; end
["!foo%21bar", "!a%2521b"].each do |tag|
  Psych.add_tag(tag, Lt)
  yaml = Psych.dump(Tagged.new(tag))
  p yaml, Psych.unsafe_load(yaml).class
end
