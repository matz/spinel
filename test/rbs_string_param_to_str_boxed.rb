# An object whose class defines #to_str, passed where a signature types
# a parameter as String, is that String also where the call passes it
# boxed: a def under a condition, an optional parameter, a splat.
class TS
  def to_str = "ts"
end
#: (String, ?String) -> String
if ARGV.empty? then def join2(a, b = "-") = a + b end
puts join2("y", TS.new)
puts join2("z")

#: (String, String) -> String
def join3(a, b) = a + b
args = ["y", TS.new]
puts join3(*args)

class NoConv; end
begin
  join3(*["y", NoConv.new])
rescue TypeError => e
  puts e.class
end
