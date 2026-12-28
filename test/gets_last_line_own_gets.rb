# gets and readline on a value that may be an IO, a StringIO or an object with a gets of its own set $_ where the builtin one answers
require 'stringio'
class Src
  def initialize(a) = @a = a
  def gets(*) = @a.shift
  def readline(*) = @a.shift || "none"
end
class Sub < Src
end
class Up < StringIO
  def gets(*) = super&.upcase
  def readline(*) = super.upcase
end
def last(io)
  $_ = "before"
  l = io.gets
  [l, $_]
end
def last_line(io)
  $_ = "before"
  l = io.readline
  [l, $_]
end
def chomped(io) = [io.gets(chomp: true), $_]
def blk(io)
  $_ = "before"
  [1, 2].each { io.gets }
  $_
end
def walk(io)
  l = []
  while io.gets
    l << $_
    break if l.size > 2
  end
  l
end
def fwd(io, sep = "\n", &block)
  $_ = "before"
  l = io.gets(sep, &block)
  [l, $_]
end
def fwd_line(io, &block)
  io.readline(&block)
  $_
end
n = 0
pick = ->(io) { n += 1; io }
def once(pick, io)
  pick.(io).gets
  $_
end
p last(StringIO.new("a\nb\n"))
p last(StringIO.new(""))
p last(Src.new(["q"]))
p last(Sub.new(["s"]))
p last(Up.new("up\n"))
p last_line(StringIO.new("a\nb\n"))
p last_line(Src.new(["q"]))
p last_line(Up.new("up\n"))
begin
  last_line(StringIO.new(""))
rescue EOFError => e
  p e.message
end
p chomped(StringIO.new("c\nd\n"))
p chomped(Src.new(["e"]))
p blk(StringIO.new("1\n2\n3\n"))
p blk(Src.new(["x", "y"]))
p walk(StringIO.new("1\n2\n"))
p walk(Src.new(["x", "y"]))
p once(pick, StringIO.new("o\n"))
p once(pick, Src.new(["o"]))
p n
r, w = IO.pipe
w.puts "io"
w.close
p last(r)
[StringIO.new("a\nb\n"), Src.new(["q", "r"])].each do |s|
  p fwd(s)
  p fwd(s) { raise "not called" }
end
p fwd(StringIO.new("a,b"), ",")
p fwd_line(StringIO.new("l\n")) { raise "not called" }
p fwd_line(Src.new(["q"])) { raise "not called" }
