# print of a splat to a reassigned $stdout calls the object's write, not a print it has: an object, a StringIO subclass, a Tempfile
require 'stringio'
require 'tempfile'
class Own
  def initialize = @l = []
  attr_reader :l
  def write(*a) = (@l << [:write, a]; a.size)
  def print(*a) = (@l << [:print, a]; nil)
  def puts(*a) = (@l << [:puts, a]; nil)
end
class Siw < StringIO
  def print(*a) = raise("Siw#print")
  def write(*a) = super(*a.map { |x| "<#{x}>" })
end
def cap(io)
  old = $stdout
  $stdout = io
  yield
  io
ensure
  $stdout = old
end
def pr(*a) = print(*a)
def last(a)
  $_ = "LAST"
  print(*a)
end
class Sw < StringIO
  def write(*a) = super(*a.map { |x| "(#{x})" })
end
class Rd
  attr_reader :print, :l
  def initialize = (@l = []; @print = 1)
  def write(*a) = (@l << a; a.size)
end
[Kernel, 3].each { |k| p k }
p cap(StringIO.new) { pr("a", 1) }.string
p cap(Own.new) { pr("a", "b") }.l
p cap(Own.new) { last([]) }.l
p cap(Siw.new) { pr("a", 2) }.string
f = Tempfile.new("op")
cap(f) { pr("t", 1); last([]) }
f.flush
p File.read(f.path)
f.print(*["x", "y"])
f.flush
p File.read(f.path)
o = Own.new
o.print(*[1, 2])
p o.l
p cap(Own.new) { $stdout.print(*[1, 2]) }.l
p cap(Own.new) { puts(*[1, 2]) }.l
p cap(Sw.new) { pr("a", 2) }.string
p cap(Sw.new) { last([]) }.string
p cap(Rd.new) { pr("a", 2) }.l
p cap(Rd.new) { last([]) }.l
