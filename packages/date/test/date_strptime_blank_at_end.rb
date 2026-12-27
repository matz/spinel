# %n and %t in a strptime format need something left in the string.
require "date"

[["a", "a%t"], ["a ", "a%t"], ["ab", "a%tb"], ["a \n b", "a%nb"], ["a", "a "], ["", "%t"], ["", "%n"], ["", " "],
 ["x", "%t"], ["a1", "a%n%d"], ["2001-02-03", "%F%t"], ["2001-02-03\n", "%F%n"], ["2001-02-03", "%F "]].each do |s, f|
  p [s, f, Date._strptime(s, f), DateTime._strptime(s, f)]
end
begin
  Date.strptime("2001 2 3", "%Y %m %d%t")
rescue Date::Error => e
  puts e.message
end
puts Date.strptime("2001 2 3 ", "%Y %m %d%t")
