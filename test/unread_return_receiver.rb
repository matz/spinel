# A call whose value is kept reads the methods its receiver may reach, not
# every method of its name: `outputs = Decision.emit(...)` reads
# Decision.emit, and Columns#emit, which only statements call, stays a void
# C function. A receiver of two classes reads both of their methods.
class Sink
  def initialize
    @parts = []
  end
  attr_reader :parts

  def add(x)
    @parts << x
  end
end

class Columns
  def initialize(n) = (@n = n)

  def emit(sink, prefix)
    sink.add(prefix + "c") if @n > 0
  end
end

class Lookups
  def initialize(n) = (@n = n)

  def emit(sink, prefix)
    return if @n == 0
    sink.add(prefix + "l")
  end
end

module Decision
  def self.emit(sink, prefix)
    sink.add(prefix + "d") if prefix.size > 0
  end
end

# a receiver of either Pen or Ink reads both marks; Tag#mark, which only a
# statement calls, stays void
class Pen
  def mark(sink)
    sink.add("pen") if sink.parts.size < 9
  end
end

class Ink
  def mark(sink)
    return if sink.parts.empty?
    sink.add("ink")
  end
end

class Tag
  def mark(sink)
    sink.add("tag") if sink.parts.size > 1
  end
end

# a receiverless call in a class method runs on the class itself: Plan.lay's
# value is read there, and Layer#lay, an instance method only a statement
# calls, stays void
class Layer
  def lay(sink, prefix)
    sink.add(prefix + "y") if prefix.size > 0
  end
end

class Plan
  def self.lay(sink, prefix)
    sink.add(prefix + "p") if prefix.size > 0
  end

  def self.go(sink)
    out = lay(sink, "g")
    out.size
  end
end

sink = Sink.new
Columns.new(1).emit(sink, "a")
Lookups.new(1).emit(sink, "b")
outputs = Decision.emit(sink, "x")
p outputs
Tag.new.mark(sink)
p [Pen.new, Ink.new].map { |o| o.mark(sink) }.size
p sink.parts
Layer.new.lay(sink, "l")
p Plan.go(sink)
p sink.parts
