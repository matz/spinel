# Module#include? with a module held in a local that may also be nil, on
# Object, on a class of the program and on a class read out of a mixed Array.
module Loops
  def lp = 1
end
module Other
end
include Loops
class C
  include Loops
end
m = Loops
m = nil if ARGV.size > 99
p Object.include?(m)
p Object.include?(Loops)
p C.include?(m)
o = [Other, nil][0]
p C.include?(o), Object.include?(o)
[nil, 1, "s", String, Comparable].each do |v|
  p((C.include?(v) rescue [$!.class, $!.message]))
end
k = [C, 1][0]
p k.include?(m), k.include?(Loops), k.include?(o)
p((k.include?([nil, Loops][0]) rescue $!.message))
