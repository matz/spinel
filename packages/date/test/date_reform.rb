require "date"

puts Date.civil(1582, 10, -17)
puts Date.civil(1582, 10, -18)
puts Date.civil(1752, 9, -19, Date::ENGLAND)
p Date.valid_civil?(1582, 10, -22)
puts Date.new(1582, 9, 10) >> 1
puts Date.new(1582, 11, 14) << 1
puts DateTime.new(1582, 9, 10, 12, 0, 0, "+02:00") >> 1
p ((Date.new(2001, 2, 3) + 0.5) >> 1).day_fraction
puts Date.new(2001, 1, 31) >> -0.5
begin
  Date.new(2001, 1, 31) >> "1"
rescue TypeError
  puts "invalid right operand"
end
begin
  Date.new(2001, 1, 31) << nil
rescue TypeError
  puts "invalid left shift operand"
end
