# puts and print of a splat to a reassigned $stdout, in a program where Kernel is a value too
require 'stringio'
def cap(io)
  old = $stdout
  $stdout = io
  yield
  io
ensure
  $stdout = old
end
def say(*a) = puts(*a)
def pr(*a) = print(*a)
[Kernel, 3].each { |k| p k }
p cap(StringIO.new) { say(1, 2) }.string
p cap(StringIO.new) { pr(1, 2) }.string
def last(a)
  $_ = "LAST"
  print(*a)
end
p cap(StringIO.new) { last([]) }.string
class Wo
  def initialize = @l = []
  attr_reader :l
  def write(*a) = (@l << a; a.size)
end
p cap(Wo.new) { say(1, 2) }.l
p cap(Wo.new) { last(["a"]) }.l
p cap(Wo.new) { Kernel.puts(*[1, 2]) }.l
[Kernel, $stdout].each { |k| k.puts(*[:k, 3]) }
