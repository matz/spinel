# IO#nonblock with a block (io/nonblock): O_NONBLOCK is set as the argument
# says for the block, which gets the IO, and the flags come back however
# the block ends.
require "io/nonblock"
r, w = IO.pipe
r.nonblock = false
p r.nonblock?
p(r.nonblock { |io| [io.equal?(r), io.nonblock?] })
p r.nonblock?
p(r.nonblock(false) { |io| io.nonblock? })
r.nonblock = true
p(r.nonblock(false) { |io| io.nonblock? }, r.nonblock?)
r.nonblock = false
begin
  r.nonblock { |io| raise ArgumentError, "inside #{io.nonblock?}" }
rescue ArgumentError => e
  p e.message, r.nonblock?
end
x = r.nonblock { |io| next 7 }
p x, r.nonblock?
y = r.nonblock { |io| break 9 }
p y, r.nonblock?
def first_line(io)
  io.nonblock { |i| return i.nonblock? }
  :unreached
end
p first_line(r), r.nonblock?
p(r.nonblock { |io| io.nonblock { |j| j.nonblock(false) { |k| k.nonblock? } } }, r.nonblock?)
n = 0
r.nonblock { n += 1 }
p n
begin
  r.nonblock
rescue LocalJumpError => e
  p e.class
end
f = File.open(__FILE__)
p f.nonblock?, f.nonblock { |g| g.nonblock? }, f.nonblock?
w.write("data\n")
p(r.nonblock { |io| io.gets })

# a class of the program's own with a nonblock keeps it, also through a
# value only the run time knows
class Gate
  def nonblock
    yield :gate
  end
end
p Gate.new.nonblock { |g| g }
blk = proc { |io| io.nonblock? }
p r.nonblock(&blk), r.nonblock?
p r.nonblock(nil, &blk), r.nonblock(1, &blk)
flag = false
p(r.nonblock(flag) { |io| io.nonblock? })
def run(io) = io.nonblock { |i| i.nonblock? }
p run(r), run(r)
vals = [r, Gate.new]
p vals.map { |v| v.nonblock { |x| x.class } }, r.nonblock?
