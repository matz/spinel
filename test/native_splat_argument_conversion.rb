# An argument that a splat, or a super with `**k`, hands to a native
# class's method is converted and checked as one written out is.
require 'stringio'
require 'strscan'

class Text
  def initialize(s) = @s = s
  def to_str = @s
end

class Five
  def to_int = 5
end

def err
  yield
rescue TypeError => e
  puts e.message
end

p StringIO.new(*[Text.new(+"abc")]).read
err { StringIO.new(*[65]) }
p StringIO.new(*[nil]).string
p StringScanner.new(*[Text.new("ab")]).scan(/a/)
err { StringScanner.new(*[1]) }

class Rest < StringIO
  def initialize(*a) = super
end
p Rest.new(Text.new(+"abc")).read, Rest.new(nil).string, Rest.new(+"a", nil).string
err { Rest.new(65) }

class Keys < StringIO
  def initialize(s, **k) = super
end
p Keys.new(Text.new(+"abc")).read, Keys.new(nil).string
err { Keys.new(65) }

class Two < StringIO
  def initialize(s) = super(s, nil, **{})
end
p Two.new(nil).string, Two.new(Text.new(+"abc")).read

io = StringIO.new(+"0123456789")
io.seek(*[Five.new])
p io.read
err { io.seek(*["x"]) }

# the conversions run in the arguments' order, ahead of the call
class Loud
  def initialize(v) = @v = v

  def to_int
    puts "to_int #{@v}"
    @v
  end

  def to_str
    puts "to_str #{@v}"
    GC.start
    "#{@v}" * 40
  end
end
def seek(io, *a) = io.seek(*a)
seek(io, Loud.new(-3), Loud.new(2))
p io.read
err { seek(io, Loud.new(1), "x") }
def open(*a) = StringIO.new(*a)
p open(Loud.new("ab"), "r").read.size
p Rest.new(Loud.new("cd"), "r").read.size
