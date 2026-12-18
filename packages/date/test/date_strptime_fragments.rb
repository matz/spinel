require "date"

puts Date.strptime("2002-03-14 11:22:33", "%Y-%m-%d")
puts Date.strptime("2002-03-14T11:22:33Z", "%F")
puts Date.strptime("Thu Mar 14 2002 trailing", "%a %b %d %Y")
puts DateTime.strptime("1.5 +0900", "%s.%N %z").iso8601(3)
puts DateTime.strptime("-1.25", "%s.%N").iso8601(3)
puts DateTime.strptime("981158400.123456789", "%s.%N").iso8601(9)
puts DateTime.strptime("2001 Sat 01", "%Y %a %H")
puts Date.strptime("2001-02 Sat", "%Y-%m %a")
begin
  Date.strptime("2001 Sun", "%Y %a")
rescue Date::Error
  puts "invalid date"
end
