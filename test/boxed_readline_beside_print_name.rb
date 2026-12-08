# x.readline on a value typed at run time, in a program that reopens Kernel
# and names print, where no readline of Kernel's is compiled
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
NAMES = [:print]
srcs = [r, Feed.new]
p srcs[0].readline
p srcs[1].readline
