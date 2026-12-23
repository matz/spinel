# A method defined under a run-time condition whose String parameters
# take an object with to_str through the condition's entry.

class TS
  def to_str = "ts"
end

class NoStr
end

#: (String, ?String) -> String
if ARGV.empty? then def join2(a, b = "-") = a + b end
puts join2("y", TS.new)
puts join2("y")

if ARGV.empty? then def join3(a, b = "-") = a + b end
puts join3("z", TS.new)

#: (String, ?String) -> String
if ARGV.empty? then def join4(a, b = "-") = a + b end
begin
  join4("w", NoStr.new)
rescue TypeError => e
  puts e.message
end
# a builtin value with no to_str raises too, signature or not
begin
  join4("w", 1)
rescue TypeError => e
  puts e.message
end
begin
  join3("w", :s)
rescue TypeError => e
  puts e.message
end
begin
  join4("w", true)
rescue TypeError => e
  puts e.message
end
