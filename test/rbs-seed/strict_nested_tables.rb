# spinel: rbs-seed-check
# A nested signature leaves the layout to inference but still requires an Array.
class StrictNestedTables
  def initialize
    @rows = [["a"]]
  end
  def self.strings(rows) = rows
  def self.integers(rows) = rows
  def self.floats(rows) = rows
end

StrictNestedTables.new
p StrictNestedTables.strings([["a"]])
p StrictNestedTables.integers([[1]])
p StrictNestedTables.floats([[1.5]])
