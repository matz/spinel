# A builtin calls methods by itself: `loop` the `result` of a StopIteration,
# IO.copy_stream its source's `readpartial`. A package's method of such a name,
# on an object that only a `send` makes, stopped the compiler.
require "erb"
require "stringio"
require "tempfile"

class Page
  def template = ERB.new("x")
  def file = Tempfile.new("page")
end

e = [1, 2].each
p(loop { p e.next })
p Page.new.send(:template).class

out = StringIO.new
IO.copy_stream(StringIO.new("abc"), out)
p out.string

f = Page.new.__send__(:file)
f.write("def")
f.rewind
IO.copy_stream(f, out)
p out.string
f.close!

# A Range calls Date#succ, an alias of its `next`.
require "date"
class Maker
  def from = Date.new(2024, 1, 30)
  def to = Date.new(2024, 2, 1)
end
def days(a, b) = (a..b).map { |d| d.to_s }
m = Maker.new
p days(m.send(:from), m.send(:to)), days(1, 3)
