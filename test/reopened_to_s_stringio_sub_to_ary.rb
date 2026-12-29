# StringIO's puts asks an object for to_ary before it uses a reopened
# to_s, also for an instance of a Range subclass; a Range with no bound
# keeps its dots.
class Range; def to_s = "R"; end
class MyRange < Range; def to_ary = ["ARY"]; end
require "stringio"
s = StringIO.new
s.puts(MyRange.new(1, 2))
p s.string
