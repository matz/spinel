# Object#display(port) writes the receiver to the port with its write and
# answers nil, for a program's object (with or without a receiver written)
# and for builtin values; the receiver is evaluated ahead of the port.
require "stringio"

class Point
  def initialize(v) = @x = v
  def to_s = "P#{@x}"
  def show(io) = display(io)
  def self_show(io) = self.display(io)
end

class Port
  def initialize = @got = []
  def write(*a) = (@got << a.map(&:to_s); a.size)
  def got = @got
end

class Own
  def display(io = $stdout) = io.write("own!")
end

def make(v, log) = (log << "recv"; Point.new(v))
def port(io, log) = (log << "port"; io)

io = StringIO.new
log = []
p make(1, log).display(port(io, log))
p log
p Point.new(2).show(io)
Point.new(3).self_show(io)
[1, "a", nil, :s, 2.5, [1, 2]].each { |v| v.display(io) }
[1, "b", Point.new(4)].each { |v| v.display(io) }
p io.string

pt = Port.new
Point.new(5).display(pt)
"x".display(pt)
p pt.got

io2 = StringIO.new
Own.new.display(io2)
7.display(io2)
Point.new(6).display(io2)
[Own.new, 8, Point.new(9)].each { |v| v.display(io2) }
p io2.string

Point.new(7).display($stdout)
puts
