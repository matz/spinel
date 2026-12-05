# A value that stays boxed, stored through an Array parameter, still makes
# the parameter and the caller's Array general. The store waits for the
# settled types (it is decided in the re-narrow, not while the fixpoint
# runs), and then widens `a`, the caller's `@a` and the local `buf` with it:
# kept Array[Float], the Symbol and the String would have been refused at
# run time, or the writes lost to a copy.
class Holder
  def initialize = (@a = Array.new(2, 0.0))
  def run(v) = Tool.put(@a, v)
  def show = p(@a)
end

module Tool
  def self.put(a, v)
    a[1] = v
    0
  end
end

def pick(i) = i.odd? ? 2.5 : :sym
def word(i) = i.odd? ? 1.5 : "s"

h = Holder.new
h.run(pick(1))
h.show
h.run(pick(2))
h.show

buf = Array.new(2, 0.0)
Tool.put(buf, word(ARGV.size + 2))
p buf
