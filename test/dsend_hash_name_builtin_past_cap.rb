# A public_send whose name is read from a Hash, on a boxed Range that holds a
# Time range or a Date range, answers a builtin name beside many others.
require "bigdecimal"
require "date"

CHECKS = { cover: :cover?, include: :include?, first: :first }

def check(kind, value, range)
  range.public_send(CHECKS[kind], value)
end

p check(:cover, Time.at(5), Time.at(1)..Time.at(9))
p check(:cover, Date.new(2020, 1, 2), Date.new(2020, 1, 1)..Date.new(2020, 2, 1))
p check(:cover, Time.at(50), Time.at(1)..Time.at(9))
p check(:include, Date.new(2020, 3, 2), Date.new(2020, 1, 1)..Date.new(2020, 2, 1))
p check(:cover, 3, 1..9)
