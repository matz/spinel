# A method a reopening of String defines whose name nil answers itself
# (to_a, to_h, to_s, inspect, to_i): called on a local that may hold nil,
# nil's own method answers for nil, the program's for a String.
class String
  def to_a = [:mine, self]
  def to_h = { mine: self }
  def to_s = "S" + self
  def inspect = "I"
  def to_i = 77
end
x = ARGV.size > 5 ? "q" : nil
y = ARGV.size < 5 ? "q" : nil
puts x.to_a.size, y.to_a.size
puts x.to_h.size, y.to_h.size
puts x.to_s.size, y.to_s.size
puts x.inspect.size, y.inspect.size
puts x.to_i, y.to_i
