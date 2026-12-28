# A StringIO subclass with its own puts or write sees the values a write
# gets, as they are.
class Integer; def to_s(*) = "I"; end
require "stringio"
class Own < StringIO
  def puts(*a) = super(*a.map { |v| "own#{v.inspect}" })
end
o = Own.new
o.puts 9
p o.string
class OwnWrite < StringIO
  def write(*a) = super(*a.map(&:inspect))
end
w = OwnWrite.new
w.print 1
p w.string
