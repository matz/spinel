require "date"

third = DateTime.new(2001, 2, 3, 4, 5, Rational(1, 3))
p third.strftime("%1000N") == "3" * 1000
p third.strftime("%100000N" + " " * 100) == "3" * 100000 + " " * 100
p third.strftime("%20L") == "3" * 20
p DateTime.new(2001, 2, 3, 4, 5, Rational(1, 8)).strftime("%25N")
p Date.new(2001, 2, 3).strftime("%40N")
begin
  third.strftime("%100000N")
rescue Errno::ERANGE
  puts "width exceeds output limit"
end
