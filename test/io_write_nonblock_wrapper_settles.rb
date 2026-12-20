# A wrapper of IO#write_nonblock narrows a guarded read to an Integer only
# where every method the call can reach returns an Integer or a marker symbol.
# Other#write_piece returns nil, which reaches the same call once a chain of
# calls has typed its receiver, so the read stays whatever the caller passed.
class Writer
  def initialize(io)
    @io = io
  end

  def write_piece(bytes)
    @io.write_nonblock(bytes, exception: false)
  end
end

class Other
  def write_piece(bytes)
    nil
  end
end

def show(value)
  value.inspect
end

def chain3(x) = [x].first
def chain2(x) = chain3(x)
def chain1(x) = chain2(x)

def run(writer, bytes)
  result = writer.write_piece(bytes)
  if result == :wait_writable
    "wait"
  else
    show(result)
  end
end

_, w = IO.pipe
p run(Writer.new(w), "x")
p run(chain1(Other.new), "x")
