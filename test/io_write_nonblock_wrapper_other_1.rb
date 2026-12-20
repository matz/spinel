# A method of the same name that no def defines (an attr_reader, a Struct member, Array#pop) can answer the guarded call with nil; the read stays boxed.
class Writer
  def initialize(io) = @io = io
  def write_piece = @io.write_nonblock("x", exception: false)
end
def show(v) = v.inspect
class Other
  attr_reader :write_piece
end
def run(wr)
  r = wr.write_piece
  r == :wait_writable ? "wait" : show(r)
end
_, w = IO.pipe
p run(Writer.new(w))
p run(Other.new)
