class ProcReceiver
  def initialize(value)
    @value = value
  end

  def reader
    -> { -> { @value } }
  end

  def identity
    -> { -> { self } }
  end
end

a = ProcReceiver.new(4)
b = ProcReceiver.new(8)
read = a.reader
nested = b.instance_exec(&read)
GC.start
p nested.call
p nested.binding.receiver.equal?(b)
p read.call.call
p b.instance_exec(&a.identity).call.equal?(b)

class ProcReceiver
  def from_builtin(obj)
    obj.instance_exec { -> { -> { self } } }
  end
end

f = a.from_builtin("hello")
p f.call.call
p b.instance_exec(&f).call.equal?(b)

# A value receiver needs a fresh box on plain calls.
class ProcReaderValue
  def initialize(n)
    @n = n
  end

  def reader
    -> { -> { @n } }
  end
end

f = ProcReaderValue.new(7).reader
g = 4.instance_exec(&f)
p f.call.call, g.call

class Maker
  def make(p = -> { self }) = p
end
maker = Maker.new
outer = -> { self; maker.make }
p b.instance_exec(&outer).call.equal?(maker)
explicit = -> { self; maker.make(-> { self }) }
p b.instance_exec(&explicit).call.equal?(b)

# The captured receiver and its bare-call lookup survive a later rebind.
def size = 99
outer = -> { -> { [self, size] } }
nested = "abcd".instance_exec(&outer)
GC.start
p nested.call
p "xy".instance_exec(&nested)
p nested.call
p outer.call.call[1]
