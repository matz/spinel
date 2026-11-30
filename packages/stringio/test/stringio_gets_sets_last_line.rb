# StringIO#gets and #readline set $_ to the line they answer, as CRuby's do
# ($_ read nil). The method that reads $_ is the one whose calls write it:
# $_ is the frame's in CRuby, its blocks included. A class's own gets does
# not write it.
require "stringio"

io = StringIO.new(+"this>is>an>example")
io.gets(">"); p $_
io.gets(">", 2); p $_
io.readline(chomp: true); p $_
p io.gets, $_

io = StringIO.new(+"x\ny\n")
n = 0
while io.gets
  n += 1
  p [n, $_]
end

$_ = "mine"
p $_
p StringIO.new(+"q\n").gets.chomp, $_

class Feed
  def gets = "feed"
end
Feed.new.gets
p $_

def reader(io)
  io.gets
  [1].each { io.gets }
  $_
end
p reader(StringIO.new(+"r1\nr2\n"))

# readline at the end sets $_ to nil before it raises EOFError
io = StringIO.new(+"one\n")
io.readline
begin
  io.readline
rescue EOFError => e
  p e.message
end
p $_
