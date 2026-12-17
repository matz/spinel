# An operator the program defines in a reopened builtin class (Time, String)
# runs for a receiver held in a slot of more than one type.
class Time
  def +(other) = Time.at(to_i + other * 2)
  def -(other) = Time.at(to_i - other * 3)
end
t = Time.at(0)
t = nil if ARGV.size > 99
p (t + 5).to_i
u = Time.at(100)
u = 1..3 if ARGV.size > 99
p (u - 5).to_i
class String
  def plus(o) = "plus"
  alias_method :+, :plus
end
s = "a"
s = nil if ARGV.size > 99
p s + "b"
n = 4
n = "x" if ARGV.size > 99
p n + 1
m = nil
m = Time.at(0) if ARGV.size > 99
begin
  m + 1
rescue NoMethodError => e
  p e.class
end
