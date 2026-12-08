# x.gets on a value typed at run time, in a program that reopens Kernel and
# names print, whose form with no arguments reads $_: a bare gets is not
# compiled there, but x's own gets is
class Feed
  def gets = "own"
end
module Kernel
  def zork = 1
end
NAMES = [:print, :puts]

r, w = IO.pipe
w.puts "piped"
w.close
srcs = [r, Feed.new, 1]
p srcs[0].gets
p srcs[1].gets
begin
  srcs[2].gets
rescue NoMethodError => e
  p e.class
end
p NAMES
