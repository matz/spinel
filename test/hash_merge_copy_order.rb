# The other hash is evaluated before the receiver is copied.
h = {1 => 1, :tag => "mixed"}
other = {1 => 2}
p h.merge((h[1] = 9; other)) { |key, old, value| [key, old, value] }
p h
p h.merge(other) {}
p h.merge(other) { |*args| args }

# The copy is independent of the original and keeps its default.
words = Hash.new("none")
words["x"] = "old"
more = {"x" => "!"}
r = words.merge((words["x"] = "new"; more)) { |_, old, value| old + value }
p words, r, r["missing"]

# Conversion happens inside merge, after the copy has been made.
class Source
  def initialize(hash)
    @hash = hash
  end

  def to_hash
    @hash[1] = 100
    {1 => 2}
  end
end
p h.merge(Source.new(h)) { |_, old, value| old + value }
p h

# Later values are read after the preceding conflict has been resolved.
source = {1 => 3, 2 => 4, 3 => 5}
p h.merge(source) { |_, old, value|
  source[2] = 99
  source.delete(3)
  old + value
}
