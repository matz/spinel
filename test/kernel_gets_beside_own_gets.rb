# Kernel.gets is Kernel's, whatever other class has a gets of its own; so is
# the Kernel arm of a gets on a value typed at run time in a program that
# reopens Kernel
class Feed
  def gets = "own"
end
module Kernel
  def zork = 1
end

p Kernel.gets
def read_from(src) = src.gets
p read_from(Kernel)
p read_from(Feed.new)

r, w = IO.pipe
w.puts "piped"
w.close
p [r, Feed.new][0].gets
p [r, Feed.new][1].gets
r2, w2 = IO.pipe
w2.puts "a", "b"
w2.close
Thread.new([r2, 1][0]) do |io|
  while (line = io.gets)
    p line
  end
end.join
p Kernel.gets
p Kernel.gets
begin
  [1, r][0].gets
rescue NoMethodError => e
  p e.class
end
