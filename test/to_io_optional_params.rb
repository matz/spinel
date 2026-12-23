# An object whose #to_io takes only optional parameters stands for its IO
class Pipe
  def initialize
    @r, @w = IO.pipe
  end
  def to_io(side = :w) = side == :w ? @w : @r
  def write_end = @w
end

class KwPipe
  def initialize
    @r, @w = IO.pipe
  end
  def to_io(read: false, **) = read ? @r : @w
end

pi = Pipe.new
rs, ws, = IO.select(nil, [pi], nil, 0)
p rs, ws.size, ws[0].equal?(pi)
kp = KwPipe.new
p IO.select(nil, [kp], nil, 0)[1].size
pi.write_end.write("x")
p IO.select([pi], nil, nil, 0)

# a default that reads the object
class RdPipe
  def initialize = (@r, @w = IO.pipe)
  def to_io(s = @w) = s
end
p IO.select(nil, [RdPipe.new], nil, 0)[1].size
