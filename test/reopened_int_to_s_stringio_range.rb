# A reopened Integer#to_s converts the Integers that StringIO's puts,
# print, write and << write, and the bounds of an Integer Range's to_s.
class Integer; def to_s(*) = "I!"; end
require "stringio"
s = StringIO.new
s.puts 1
s << 2
s.print 3, 4
s.write 5
s.puts [7, [8]]
p s.string
puts "%s" % 1
puts format("%s-%s", 1, 2)
puts String(1)
puts [[1, 2], [3]].join(",")
puts [[1]]
puts({ a: 1 }.values)
puts [1, nil]
puts (1..3)
puts (1...4)
puts "#{1..2}"
p (1..3).to_s
p (1..3)
x = [1..2, "a"].first
puts x
puts (1..), (..2), (nil..nil)
begin
  [1, 2][5..9] = 3
rescue RangeError => e
  puts e.message
end
class Own < StringIO
  def puts(*a) = super(*a.map { |v| "own#{v.inspect}" })
end
o = Own.new
o.puts 9
p o.string
