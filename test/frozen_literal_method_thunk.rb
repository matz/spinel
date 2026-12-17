# The only use of this literal is in the cached Method thunk's default.
def target(x = "thunk-only") = x
class Source
  def visit(x)
    yield x
  end
end

items = [Source.new, 1]
items[0].visit(method(:target)) { |m| puts m.call }
GC.start
puts method(:target).call
