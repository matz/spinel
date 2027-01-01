# Numeric elements render as US-ASCII. Only a separator that is used
# and contains a high byte can change the encoding.
p [1, 2].join.encoding.name
p [1, 2].join("a".b).encoding.name
p [1, 2].join("é").encoding.name
p [1, 2].join("\xff".b).encoding.name
p [1].join("\xff".b).encoding.name
p [1.5, 2.5].join.encoding.name
p [1.5].join("\xff".b).encoding.name
p [1.5, 2.5].join("\xff".b).encoding.name
p [1.5, 2.5].join("é").encoding.name
ints = [1, 2]
ints.clear
p ints.join("\xff".b).encoding.name
floats = [1.5, 2.5]
floats.clear
p floats.join.encoding.name

# An ASCII-only nested Array cannot make the outer buffer binary.
# A high byte in that Array can, as can a leading outer binary String.
p [["".b, "a"]].join.encoding.name
p [["a".b]].join.encoding.name
p [["a".b], "é"].join.encoding.name
p [["a".b], "\xff".b].join.encoding.name
p [["a".b], "b"].join("é").encoding.name
p [[]].join.encoding.name
p [["".b, nil, "a"]].join.encoding.name
p [["".b, "\xff".b]].join.encoding.name
p ["a".b, ["".b, "a"]].join.encoding.name
class Rows
  def to_ary = ["a".b]
end
p [Rows.new].join.encoding.name

# Both types reach the same boxed call site.
def render(row)
  p row.join.encoding.name
  p row.join("\xff".b).encoding.name
end
render([1, 2])
render([1.5, 2.5])

# The first converted String supplies its encoding even when it is empty.
class EmptyBinary
  def to_str = "".b
end
class EmptyFallback
  def to_s = "".b
end
class EmptyAscii
  def to_str = (+"").force_encoding("US-ASCII")
end
p [EmptyBinary.new].join.encoding.name
p [EmptyFallback.new, "x"].join("\0").encoding.name
p [EmptyAscii.new, "x"].join.encoding.name
p [EmptyBinary.new, "é"].join.encoding.name
p [EmptyBinary.new, "x"].join("é").encoding.name
p ["a", EmptyBinary.new].join.encoding.name

# The first built-in conversion sets the encoding of a mixed Array.
def mixed(value, tail)
  p [value, tail].join.encoding.name
end
mixed(true, "a")
mixed(false, "a".b)
mixed(1.0, "a")
mixed(:foo, "a".b)
mixed(:é, "a")
mixed(:foo, "é")
mixed(false, "\xff".b)
