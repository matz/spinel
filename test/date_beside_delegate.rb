# date and delegate in one program: a delegator's __send__ may reach every
# method of Date.
require "date"
require "delegate"
class Day < SimpleDelegator
  def label = "#{year}/#{month}"
end
d = Date.new(2024, 2, 3)
p d.year
w = Day.new(d)
p w.year, w.label, w.jd
begin
  d.hour
rescue NoMethodError => e
  puts e.message
end
p DateTime.new(2024, 2, 3, 4, 5, 6).hour
class Own < Date
  def min = 99
  def sec = 98
  def parts = [min, minute, sec, second]
end
p Own.new(2020, 1, 1).parts
