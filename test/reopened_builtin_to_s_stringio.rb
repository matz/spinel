# A reopened NilClass, Symbol or Float to_s converts what StringIO writes,
# as Kernel#puts and #print convert it.
require "stringio"
class NilClass; def to_s = "N"; end
class Symbol; def to_s = "S"; end
class Float; def to_s = "F"; end
s = StringIO.new
s.puts nil, :a, 1.5, [nil, :b]
s.print nil, :c, 2.5
puts nil, :a, 1.5, [nil, :b]
print nil, :c, 2.5, "\n"
p s.string
