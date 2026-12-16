# spinel: gc-stress
class IO
  def probe = yield "abc"
end
class File
  def probe = yield :file
end

def consume(x)
  p x
end

consume(1)
io = STDOUT
io.probe(&method(:consume))
reader = method(:consume)
f = File.open(__FILE__)
f.probe(&reader)
f.close

# The callee forwarding the block has no yield sites of its own.
def forward(io, &blk)
  io.probe(&blk)
end

def forwarded(x)
  p x
end

forwarded(2)
forward(io, &method(:forwarded))
