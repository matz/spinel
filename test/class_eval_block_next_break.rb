# A next or break of a class_eval / class_exec / module_eval block on a
# constant leaves the block with its value, as the call's value.
class Calc
  def self.double(x) = x * 2
end
module Tools
  def self.wrap(s) = "[#{s}]"
end

v = Calc.class_exec(4) do |n|
  next double(n) if n > 3
  :small
end
p v
w = Calc.class_exec(1) do |n|
  next double(n) if n > 3
  :small
end
p w

r = [1, 2, 3].map do |i|
  Calc.class_eval do
    break :stopped if i == 2
    double(i)
  end
end
p r

s = Tools.module_eval do
  next wrap("early") if true
  wrap("late")
end
p s

t = Calc.class_eval do
  [1, 2, 3].each { |x| next if x == 2; break if x == 3 }
  double(5)
end
p t
