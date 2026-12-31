# spinel: gc-stress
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

# a conversion that gives the variable of a later argument another object: that one was read already
class Sets
  def to_int
    $whence = Loud.new(0)
    -2
  end
end

$whence = Loud.new(2)
io.seek(Sets.new, $whence)
p io.read

class Holder
  def initialize(io) = (@io, @whence = io, Loud.new(2))

  def to_int
    @whence = Loud.new(0)
    -3
  end

  def go
    @io.seek(self, @whence)
    @io.read
  end
end
p Holder.new(io).go

err { io.seek(nil, Loud.new(1)) }
io.seek(-1.9, Loud.new(2))
p io.read

# ...an Integer that needs no conversion, too
class SetsInt
  def to_int
    $end = 0
    -4
  end
end

$end = 2
io.seek(SetsInt.new, $end)
p io.read

class IntHolder
  def initialize(io) = (@io, @whence = io, 2)

  def to_int
    @whence = 0
    -5
  end

  def go
    @io.seek(self, @whence)
    @io.read
  end
end
p IntHolder.new(io).go

# ...or stands in an expression, or in a local that a block assigns
$end = 2
io.seek(SetsInt.new, $end + 0)
p io.read

class ExprHolder
  attr_reader :whence

  def initialize(io) = (@io, @whence = io, 2)

  def to_int
    @whence = 0
    -5
  end

  def go
    @io.seek(self, whence)
    @io.read
  end
end
p ExprHolder.new(io).go

class Calls
  def initialize(b) = @b = b

  def to_int
    @b.call
    -6
  end
end

whence = 2
io.seek(Calls.new(-> { whence = 0 }), whence)
p io.read, whence
