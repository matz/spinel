# Ranges with no begin or no end, in an Array that StringIO's puts writes,
# beside a reopened Integer#to_s.
class Integer; def to_s(*) = "I"; end
require "stringio"
s = StringIO.new
s.puts [(nil..nil), (1..), (..2)]
p s.string
p (nil..nil).to_s
