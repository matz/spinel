# Nothing builds Late, but index(self) gives the reached method index a
# parameter of type Late. Its initializer brings both each blocks into
# reach. The blockless index call makes a collector Enumerator possible,
# so the proc paths need both the captured memo and walk's caller block.
def capture(items, memo) = items.each { p memo }
def visit(items, memo) = walk(items) { memo }
def walk(items) = items.each { yield }
def index(obj = nil) = obj

class Late
  def initialize(items)
    memo = index(self)
    capture(items, memo)
    visit(items, memo)
  end
end

p index
