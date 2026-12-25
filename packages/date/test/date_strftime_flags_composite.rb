# `#` changes the case of a name, not of a composite conversion; an unknown
# conversion comes out as written, flags and width included; %v writes a
# negative year as %Y does.
require "date"

d = DateTime.new(2001, 2, 3, 16, 5, 6, "+07:30")
b = Date.new(-45, 12, 31)
%w[%#c %^c %#r %^r %#v %^v %v %#+ %^+ %#D %#x %#a %#B %#p %#P %30c %030r %-v
   %q %5q %-q %_5J %^#i %05K %5 %- %E %5E %-日].each do |f|
  puts "#{f} [#{d.strftime(f)}] [#{b.strftime(f)}]"
end
puts d.strftime("a%5qb%-dc%_4Qx")
