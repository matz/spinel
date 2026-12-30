# Inside a subclass of StringIO, `super` in initialize answers the StringIO
# itself, as StringIO#initialize does.
require "stringio"
class Buf < StringIO
  def initialize
    super.binmode
  end
end
class Buf2 < StringIO
  def initialize(s)
    r = super
    @same = r.equal?(self)
    @cls = r.class
  end
  attr_reader :same, :cls
end
class Buf3 < StringIO
  def initialize(s, n)
    super(s)
    @n = n
  end
  def n = @n + size
end
class Buf4 < Buf3
  def initialize(s) = super(s, 2)
end
class Buf5 < StringIO
  def initialize(s)
    @w = super(s).write("zz")
    @v = [super(s)]
  end
  attr_reader :w, :v
end
b = Buf.new
b << "x"
p b.string, b.string.encoding, b.class
b = Buf2.new(+"a")
p b.same, b.cls, b.read
p Buf3.new(+"abc", 4).n, Buf4.new(+"abcd").n
b = Buf5.new(+"abc")
p b.w, b.v[0].equal?(b), b.string
