# `new` on a value that only ever holds a Class, where the class is one whose
# instances the run time does not build from the class alone: File, Dir, IO, a
# socket's, and a package's native class (StringIO, StringScanner).
require "stringio"
require "strscan"
require "socket"

class Own
  attr_reader :a
  def initialize(a = 1, b = 2) = @a = [a, b]
end

class Below < StringIO; end

class Doubled < StringIO
  def initialize(s) = super(s * 2)
end

class Made < StringIO
  def self.new(a) = "made #{a}"
end

def make(k, a) = k.new(a)
def make0(k) = k.new
def make2(k, a, b) = k.new(a, b)

p make(File, "/dev/null").path
p make(Dir, "/").path
# (a collected IO would close standard output)
out = make(IO, 1)
out.autoclose = false
p out.fileno
p make(StringIO, "text").read
p make(StringScanner, "scan me").scan(/\w+/)
p make(Own, 5).a, make(String, "s"), make(Array, 2)
p make(Below, "below").read, make(Below, "x").class
p make(Doubled, "ab").read, make(Made, 3)

server = make2(TCPServer, "127.0.0.1", 0)
p server.class, server.addr[1] > 0
server.close
p make2(StringIO, "mode", "r").read, make2(Own, 3, 4).a

p make0(StringIO).string, make0(Own).a
[File, Dir].each do |k|
  begin
    make0(k)
  rescue ArgumentError => e
    puts e.message
  end
end
[Dir, StringIO, StringScanner].each do |k|
  begin
    make(k, 5)
  rescue TypeError => e
    puts e.message
  end
end
[Integer, Comparable].each do |k|
  begin
    make(k, 1)
  rescue NoMethodError => e
    puts e.message
  end
end

# The receiver is read once, before the arguments.
class Holder
  def initialize(k) = @k = k
  def kind = (print "kind "; @k)
  def direct(a) = @k.new(a)
  def called(a) = kind.new((print "arg "; a))
end
p Holder.new(StringIO).direct("d").read
p Holder.new(Dir).called("/").path

# ...and one that may be nil or another object.
def maybe(k, a) = k.new(a)
p maybe(StringIO, "m").read
begin
  maybe(nil, "m")
rescue NoMethodError => e
  puts e.message
end

# A call known to build one class keeps its object, beside the classes above.
pair = Struct.new(:a, :b).new(1, 2)
begin
  pair[]
rescue ArgumentError => e
  puts e.message
end
p pair.dig(:b)

class Bag
  include Enumerable
  def initialize(d = nil) = @d = d.to_a
  def each(&b) = @d.each(&b)
  def +(o) = self.class.new(@d + o.to_a)
end
class Below2 < Bag; end
sum = Bag.new([1, 2]) + Below2.new([3])
p sum.to_a, sum.map { |v| v + 1 }, (Below2.new([4]) + sum).class
