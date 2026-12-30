# A native method's arguments are converted in their order, each after all of them are evaluated.
require 'stringio'

class Loud
  def initialize(v) = @v = v

  def to_int
    puts "to_int #{@v}"
    @v
  end
end

def err
  yield
rescue TypeError => e
  puts e.message
end

def tell(x)
  puts "eval #{x.class}"
  x
end

io = StringIO.new(+"0123456789")
io.seek(Loud.new(-3), Loud.new(2))
p io.read

err { io.seek(Loud.new(1), "x") }
err { io.seek("x", Loud.new(1)) }

mixed = [Loud.new(-4), 2, "s"]
io.seek(mixed[0], mixed[1])
p io.read
err { io.seek(mixed[2], mixed[0]) }

tell(io).seek(tell(Loud.new(-2)), tell(Loud.new(2)))
p io.read
p io.seek(Loud.new(1), Loud.new(0))
