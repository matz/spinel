# Object#=== calls the == the exception class defines.
class My < StandardError
  def ==(o) = o == 1
end
begin
  raise My, "a"
rescue => x
end

p x === 1, x === 2, x === x
case 1
when x then puts "hit"
else puts "miss"
end
