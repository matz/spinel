# io/nonblock: IO#nonblock? and #nonblock=.
require "io/nonblock"

f = File.open(__FILE__)
p f.nonblock?
p(f.nonblock = true)
p f.nonblock?
f.nonblock = false
p f.nonblock?
f.close
begin
  f.nonblock?
rescue IOError => e
  p e.message
end

r, w = IO.pipe
w.nonblock = true
p w.nonblock?
r.nonblock = true
p r.read_nonblock(5, exception: false)
w.write("hi")
p r.read_nonblock(5)
