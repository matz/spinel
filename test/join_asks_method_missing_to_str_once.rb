# Array#join asks an element for to_str by method_missing as often as CRuby
# does, in a program that also converts an object by Integer(): once in a
# nested array, twice for the first element that is no String.
class Counts
  def initialize(answer, admits = true) = (@answer, @admits, @asked = answer, admits, 0)
  attr_reader :asked
  def to_s = "to_s"
  def method_missing(n, *a) = n == :to_str ? @answer : super
  def respond_to_missing?(n, all = false)
    @asked += 1 if n == :to_str
    n == :to_str && @admits
  end
end

p Integer(["7", Counts.new(nil)][0])
[Counts.new(nil), Counts.new(nil, false), Counts.new("str")].each do |c|
  puts [["a", c], "b"].join("+")
  p c.asked
  puts [c, "b"].join("-")
  p c.asked
  puts ["b", 1, c].join("-")
  p c.asked
end
