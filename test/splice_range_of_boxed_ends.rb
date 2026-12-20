# A splice whose range literal's ends are read out of a boxed value
# (`a[s["a"]..s["b"]] = [x]`, s a Hash of mixed values or an object
# answering []) stores the value's elements, as one with Integer ends
# does: an Array of Strings passed in takes a String, not the Array. So
# does one whose receiver may also be an object with a []= of its own,
# where the store holds its key in a local first.
class Sel
  def initialize(a, b) = (@a, @b = a, b)
  def [](k) = k == "a" ? @a : @b
end

def splice(buffer, sel)
  buffer[sel["a"]..sel["b"]] = ["merged"]
end

def splice_paren(buffer, sel)
  buffer[(sel["a"]...sel["b"])] = ["x", "y"]
end

sel = { "a" => 0, "b" => 1, "note" => "first two" }
mixed = [1, "two", :three]
splice(mixed, sel)
words = %w[p q r].first(2)
splice(words, sel)
p mixed, words, words.map(&:upcase)

more = %w[a b c d].first(3)
splice_paren(more, Sel.new(1, 2))
p more, more.join("-")

class Grid
  def initialize = (@h = {})
  def []=(k, v)
    @h[k] = v
  end
  def [](k) = @h[k]
end
def splice_any(buffer, sel)
  buffer[sel["a"]..sel["b"]] = ["held"]
end
grid = Grid.new
splice_any(grid, sel)
rows = %w[u v w].first(3)
splice_any(rows, sel)
p grid[0..1], rows
