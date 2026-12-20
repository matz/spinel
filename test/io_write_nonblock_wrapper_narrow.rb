# The result of a method that returns IO#write_nonblock(exception: false) is an
# Integer or :wait_writable, as the call's own result is: a read guarded by
# is_a?(Integer), a case/when Integer or the else of a :wait_writable test is an
# Integer, and passing it to a method annotated for an Integer keeps the
# parameter an Integer.
class Writer
  attr_reader :io

  def initialize(io)
    @io = io
  end

  def write_piece(bytes)
    @io.write_nonblock(bytes, exception: false)
  end

  #: (Float, Integer) -> Float
  def self.credit(waited, bytes)
    remaining = waited - bytes / 1024.0
    remaining > 0.0 ? remaining : 0.0
  end

  def run_is_a(bytes)
    result = write_piece(bytes)
    if result.is_a?(Integer)
      Writer.credit(4.0, result)
    else
      -1.0
    end
  end

  def run_case(bytes)
    result = write_piece(bytes)
    case result
    when Integer then Writer.credit(4.0, result)
    else -1.0
    end
  end

  def run_wait(bytes)
    result = write_piece(bytes)
    if result == :wait_writable || result == :wait_readable
      -1.0
    else
      Writer.credit(4.0, result)
    end
  end
end

_, w = IO.pipe
writer = Writer.new(w)
p writer.run_is_a("x" * 2048)
p writer.run_case("x" * 2048)
p writer.run_wait("x" * 2048)
