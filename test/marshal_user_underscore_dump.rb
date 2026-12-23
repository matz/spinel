# Marshal.dump writes an object with a _dump as CRuby does, a `u` record of
# its class and the String _dump answers (its encoding beside it), and
# Marshal.load hands that String to the class's _load
class Ver
  attr_reader :major, :minor
  def initialize(major, minor) = (@major = major; @minor = minor)
  def _dump(level) = "#{@major}.#{@minor}"
  def self._load(s) = new(*s.split(".").map(&:to_i))
end
s = Marshal.dump(Ver.new(1, 2))
p s
v = Marshal.load(s)
p [v.class, v.major, v.minor]

# a binary String is written bare, without the encoding beside it
class Raw
  attr_reader :bytes
  def initialize(bytes) = @bytes = bytes
  def _dump(level) = @bytes.b
  def self._load(s) = new(s)
end
r = Marshal.dump(Raw.new("ab"))
p r
p Marshal.load(r).bytes.encoding

# a subclass's record names the subclass, and the _load it inherits makes one
class Ver2 < Ver
end
w = Marshal.load(Marshal.dump(Ver2.new(3, 4)))
p [w.class, w.major]

# shared: the second is a link to the first
a = Marshal.load(Marshal.dump([v, v]))
p a[0].equal?(a[1])

# marshal_dump wins over _dump
class Both
  attr_reader :how
  def initialize(how = nil) = @how = how
  def _dump(level) = "u"
  def self._load(s) = new(:_load)
  def marshal_dump = 1
  def marshal_load(x) = @how = :marshal_load
end
p Marshal.load(Marshal.dump(Both.new)).how

# _dump must answer a String
class Bad
  def _dump(level) = 1
end
begin
  Marshal.dump(Bad.new)
rescue TypeError => e
  p e.message
end

# a US-ASCII String keeps its encoding, and a record names one
class Enc
  def initialize(s) = @s = s
  def _dump(level) = @s
  def self._load(s) = new(s)
end
d = Marshal.dump(Enc.new("ab".dup.force_encoding("US-ASCII")))
p d, Marshal.dump(Marshal.load(d))
p Marshal.dump(Marshal.load("\x04\bIu:\bEnc\x06x\x06:\rencoding\"\x0FASCII-8BIT".b))

# a record that ends in a count
["\x04\bu:\bEnc", "\x04\bIu:\bEnc\x06x"].each do |s|
  begin
    p Marshal.load(s.b)
  rescue ArgumentError => e
    p e.message
  end
end

# a Time subclass's instance takes one link, so those after it hold
class Clock < Time
  def _dump(level) = "c"
  def self._load(s) = :clock
end
class Clock2 < Time
  def marshal_dump = ["d"]
end
s = "tail".b
d = Marshal.dump([Clock.at(0), s, s])
p d, Marshal.load(d)
p Marshal.dump([Clock2.at(0), s, s])
