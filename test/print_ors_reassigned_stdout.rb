# $\ after print to a reassigned $stdout: an object with a write alone, a StringIO, a pipe, with and without a splat
require 'stringio'
class Wo
  def initialize = @l = []
  attr_reader :l
  def write(*a) = (@l << a; a.size)
end
def cap(io)
  old = $stdout
  $stdout = io
  yield
  io
ensure
  $stdout = old
end
def last(a)
  $_ = "LAST"
  print(*a)
end
def file
  r, w = IO.pipe
  cap(w) { yield }
  w.close
  r.read
end
$\ = "!"
p cap(Wo.new) { last(["a", "b"]) }.l
p cap(Wo.new) { last([]) }.l
p cap(Wo.new) { print("x", "y") }.l
p cap(Wo.new) { print(1) }.l
p cap(Wo.new) { puts(*[1, 2]) }.l
p cap(Wo.new) { puts("z") }.l
p cap(StringIO.new) { last(["a", "b"]) }.string
p cap(StringIO.new) { last([]) }.string
p cap(StringIO.new) { print("x", 2) }.string
p file { last([:f, nil]) }
p file { print("x", 2) }
$\ = nil
p cap(Wo.new) { last(["a", "b"]) }.l
p cap(Wo.new) { print("x", "y") }.l
[$stdout, STDOUT].each { |o| $stdout = o; print(*%w[p q], "\n"); print("r", "\n") }
$\ = ".\n"
[$stdout, STDOUT].each { |o| $stdout = o; print(*%w[p q]); print("r") }
