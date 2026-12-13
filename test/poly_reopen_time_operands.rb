# A reopened Time#==, Time#+ and Time#- called ahead of the builtin's operand
# checks: an Array's index, include? and == call Time#== for nil, a String or
# an Integer, and Integer#== calls the reopened Time#== back.
class Time
  def ==(o) = true
  def +(o) = "plus #{o.inspect}"
  def -(o) = "minus #{o.inspect}"
end

p [Time.at(0), 3].index(nil)
p [Time.at(0), 3].index("x")
p [Time.at(0), 3].include?("s")
p [Time.at(0), 3].index(3)
p [Time.at(0), 3] == [nil, 3]
x = [Time.at(0), 3, "s", nil, :a]
p x[0] == x[1], x[0] == x[2], x[0] == x[3]
p x[1] == x[0], x[2] == x[0]
p x[0] + x[2], x[0] + x[3], x[0] - x[2], x[0] - x[4]
