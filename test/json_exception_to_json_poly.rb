# A reopened Exception#to_json whose result may be a String or an Integer:
# the hook checks the result as the generator does (a String, or TypeError).
require "json"

class Exception
  def to_json(*a)
    $flag ? {"m" => message}.to_json(*a) : 1
  end
end

$flag = true
e = (raise "boom" rescue $!)
puts JSON.generate([e])
puts JSON.generate({"err" => ArgumentError.new("bad")})

$flag = false
begin
  JSON.generate([e])
rescue TypeError => x
  puts "TypeError: #{x.message}"
end
