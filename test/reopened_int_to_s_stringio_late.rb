# A reopened Integer#to_s that comes after StringIO writes and a Range#to_s
# leaves the text they wrote before it.
require "stringio"
s = StringIO.new
s.puts 1
s.print 2
r = (1..2).to_s
def go(io) = io.puts(3)
go(s)
class Integer
  def to_s(*) = "I"
end
p s.string
p r
