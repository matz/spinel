# A lone splat on a boxed receiver goes whole to a native class's binding
# that takes any count (:rest): `io.print(*parts)` on a StringIO held as a
# value of any class. No candidate was counted for a splat call, the
# dispatch was left out, and the call raised NoMethodError for print.
require "stringio"

parts = ["a", "b"]
s = StringIO.new
box = [s, 1].first
box.print(*parts)
box.puts(*parts)
box.write(*parts)
box.print(*[])
none = parts.first(0)
box.puts(*none)
p s.string
