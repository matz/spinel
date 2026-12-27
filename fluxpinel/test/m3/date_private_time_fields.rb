# the private hour, min and sec of a Date
require "date"
class Date; def tt = [hour, min, sec, minute, second]; end
d = Date.new(2020, 1, 2); p d.tt, d.respond_to?(:hour), (d.hour rescue $!.message), Date.private_method_defined?(:hour)
t = DateTime.new(2020, 1, 2, 3, 4, 5); p t.tt, t.hour, t.minute, t.second

# minute and second are the fields, also where the program has a min or sec of its own
class OwnFields < DateTime
  def min = 99
  def sec = 98
end
d = OwnFields.new(2020, 1, 1, 1, 2, 3)
p d.min, d.minute, d.sec, d.second

class DateTime
  def min = 42
  def sec = 43
end
d = DateTime.new(2020, 1, 1, 1, 2, 3)
p d.min, d.minute, d.sec, d.second
