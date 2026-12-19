require "date"

east = DateTime.new(2001, 2, 3, 0, 30, 0, "+09:30")
west = DateTime.new(2001, 2, 3, 23, 45, 0, "-02:00")
puts east.rfc2822
puts west.rfc822
puts east.httpdate
puts west.httpdate
puts Date.new(2001, 2, 3).httpdate

class Date
  alias_method :httpdate_alias, :httpdate
end

puts DateTime.new(2001, 2, 3, 12).httpdate_alias
puts east.httpdate_alias
puts west.httpdate_alias
puts Date.new(2001, 2, 3).httpdate_alias
