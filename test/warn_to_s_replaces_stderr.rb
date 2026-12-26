# warn renders its message before it reads $stderr: a to_s that replaces the stream writes to the new one
require "stringio"
A = StringIO.new
B = StringIO.new
class M
  def to_s = ($stderr = B; "swapped")
end
def swap = ($stderr = B; "called")
def try(l)
  A.truncate(0); A.rewind; B.truncate(0); B.rewind
  $stderr = A
  yield
  $stderr = STDERR
  p [l, A.string, B.string]
end
Warning[:deprecated] = true
try("one") { warn(M.new) }
try("argument") { warn(swap) }
try("Array") { warn([M.new, "x"]) }
try("interpolated") { warn("<#{M.new}>") }
try("category") { warn(M.new, category: :deprecated) }
try("uplevel") { warn(M.new, uplevel: 0) }
try("two") { warn("x", M.new) }
try("to the first") { warn("plain") }
try("back") { $stderr = B; warn("plain") }
try("empty") { warn([]) }
