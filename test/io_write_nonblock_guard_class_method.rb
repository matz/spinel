# A write_nonblock of a program class is not IO's: the class method answers
# :other for a non-empty String, which passes neither marker test and is not
# an Integer, so `count += written` raises TypeError.
class Writer
  def self.write_nonblock(bytes, exception: true) = bytes.empty? ? 1 : :other
end

class Sub
  def initialize(writer)
    @writer = writer
  end

  def send_some(bytes)
    written = @writer.write_nonblock(bytes, exception: false)
    return 0 if written == :wait_writable || written == :wait_readable

    count = 0
    count += written
    count
  end
end

sub = Sub.new(Writer)
p sub.send_some("")
begin
  sub.send_some("x")
rescue TypeError => e
  puts e.message
end
