# Range#to_s keeps every byte of a reopened to_s's text, a NUL among them.
class Integer; def to_s(*) = "I\0!"; end
p (1..2).to_s
p (1...3).to_s
require "stringio"
s = StringIO.new
s.puts [1..2]
p s.string
