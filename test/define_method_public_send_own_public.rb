# In a define_method block, public_send of a Kernel function's name still
# calls a public method of that name the object has: a Struct member, a
# builtin superclass's or module's method, or one a visibility word opens.
require "stringio"
Row = Struct.new(:name, :format) do
  define_method(:values_by_name) { members.map { |m| public_send(m) } }
  define_method(:fmt) { public_send(:format) }
end
class Log < StringIO
  define_method(:line) { public_send(:puts, "x"); string }
end
class Quiet
  include Warning
  define_method(:go) { public_send(:warn, "w") }
end
module Loud
  public :sleep
end
class Napper
  include Loud
  define_method(:go) { public_send(:sleep, 0) }
end

row = Row.new("n", "f")
p row.values_by_name, row.fmt
p Log.new(+"").line
p Quiet.new.go
p Napper.new.go
