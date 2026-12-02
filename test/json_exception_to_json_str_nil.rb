# A reopened Exception#to_json whose result is a String or nil: a String
# is written, and nil raises TypeError as the generator does.
require "json"

class Exception
  def to_json(*a) = $flag ? "\"#{message}\"" : nil
end

$flag = true
puts JSON.generate([RuntimeError.new("a")])
$flag = false
begin
  puts JSON.generate([RuntimeError.new("a")])
rescue TypeError => x
  puts "TypeError: #{x.message}"
end
