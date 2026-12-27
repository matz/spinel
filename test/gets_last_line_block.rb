# a block given to gets or readline is not called, and $_ is set all the same
require "stringio"
def fwd(io, &block)
  $_ = "before"
  l = io.gets(&block)
  [l, $_]
end
def lit(io)
  $_ = "before"
  l = io.gets { raise "not called" }
  [l, $_]
end
def line(io, &block)
  io.readline(&block)
  $_
end
p fwd(StringIO.new("a\nb\n"))
p fwd(StringIO.new("a\nb\n")) { raise "not called" }
p lit(StringIO.new("c\n"))
p line(StringIO.new("d\n")) { raise "not called" }
r, w = IO.pipe
w.puts "e", "f", "g"
w.close
p fwd(r) { raise "not called" }
p lit(r)
p line(r) { raise "not called" }
