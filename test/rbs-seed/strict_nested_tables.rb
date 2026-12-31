# spinel: rbs-seed-check
# A nested signature leaves the layout to inference but still requires an Array.
class StrictNestedTables
  def self.strings(rows) = rows
  def self.integers(rows) = rows
  def self.floats(rows) = rows
end

p StrictNestedTables.strings([["a"]])
p StrictNestedTables.integers([[1]])
p StrictNestedTables.floats([[1.5]])
