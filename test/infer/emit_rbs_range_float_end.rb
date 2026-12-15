# --emit-rbs writes an Integer Range as Range[Integer | Float] where the
# program builds one with a Float end (1..2.5), and the return of a method
# that reads such a Range's end as untyped: CRuby answers the Float.
def span(r) = r.end - r.begin
def width(r) = r.size
class Window
  def initialize(r) = (@r = r)
  def size = @r.size
end
p width(1..2.5)
p span(1..3)
p Window.new(1..2.5).size
