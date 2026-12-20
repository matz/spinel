# An assignment-form call (`w.piece = v`, `w[k] = v`) is worth the assigned
# value, not what the setter returns, so a read of it is no write_nonblock
# result. A send of the setter's name returns what the setter returns.
class Writer
  def initialize(io)
    @io = io
  end

  def piece=(value)
    @io.write_nonblock(value, exception: false)
  end

  def []=(key, value)
    @io.write_nonblock(value + key, exception: false)
  end
end

def pick(flag) = flag ? "x" : 2

def show_setter(value) = value.inspect
def show_index(value) = value.inspect
def show_send(value) = value.inspect

def run_setter(writer, flag)
  result = (writer.piece = pick(flag))
  if result != :wait_writable
    show_setter(result)
  else
    "wait"
  end
end

def run_index(writer, flag)
  result = (writer["a"] = pick(flag))
  if result != :wait_writable
    show_index(result)
  else
    "wait"
  end
end

def run_send(writer, flag)
  result = writer.send(:piece=, pick(flag))
  if result != :wait_writable
    show_send(result)
  else
    "wait"
  end
end

_, w = IO.pipe
writer = Writer.new(w)
p run_setter(writer, true)
p run_index(writer, true)
p run_send(writer, true)
