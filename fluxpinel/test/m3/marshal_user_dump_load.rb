# _dump and _load of a class of the program (a `u` record)
class Text
  def initialize(s) = @s = s
  def _dump(limit)
    p limit
    @s
  end
  def self._load(s) = new("#{s}!")
  attr_reader :s
end
d = Marshal.dump(Text.new("é"))
p d, Marshal.load(d).s
t = Text.new("one")
a = Marshal.load(Marshal.dump([t, t, "x", t]))
p a.map { |v| v.is_a?(Text) ? v.s : v }, a[0].equal?(a[1]), a[0].equal?(a[3])

module Deep
  class Bin
    private def _dump(_) = "b\xff\0".b
    class << self
      private def _load(s) = [s, s.encoding]
    end
  end
end
d = Marshal.dump({ k: Deep::Bin.new })
p d, Marshal.load(d)

# marshal_dump comes first; a subclass takes both from its parent
class Both < Text
  def marshal_dump = [@s]
  def marshal_load(a)
    @s = a[0]
  end
end
p Marshal.load(Marshal.dump(Both.new("b"))).s
class Child < Text; end
c = Marshal.load(Marshal.dump(Child.new("c")))
p c.class, c.s

class Wrong
  def _dump(_) = 5
end
class NoLoad
  def _dump(_) = "x"
end
[Wrong, NoLoad].each do |k|
  Marshal.load(Marshal.dump(k.new))
rescue TypeError => e
  puts e.message
end
s = Text.new("single")
def s.x = 1
p Marshal.load(Marshal.dump(s)).s
