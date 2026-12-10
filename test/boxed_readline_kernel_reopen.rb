# x.readline on a value typed at run time, in a program that reopens Kernel
# and has a class with a gets and a readline of its own
class Feed
  def gets = "own gets"
  def readline = "own"
end
module Kernel
  def zork = 1
end
r, w = IO.pipe
w.puts "piped"
w.close
srcs = [r, Feed.new, Kernel, 1]
p srcs[0].readline
p srcs[1].readline
p srcs[2].readline
begin
  srcs[3].readline
rescue NoMethodError => e
  p e.class
end

# with a separator or a limit
r, w = IO.pipe
w.puts "piped", "lines", "last one"
w.close
io = [r, 1][0]
p io.gets("i"), io.readline(3), io.gets(nil), io.gets("i")
