# rbs_inline: enabled
# A `[]` whose value a module's method returns, on a value that may be anything, in a program that holds Dir as a value:
# an index, not `Dir[key]`, also in the copy of the method that an include or an `extend self` makes.
module Reads
  # @rbs fee: untyped
  # @rbs return: String
  def kind_of(fee) = fee["kind"] || "CHOSEN"

  # @rbs entry: untyped
  # @rbs return: Integer?
  def length_of(entry)
    entry["length"] if entry["type"] == "x"
  end

  # @rbs entry: untyped
  # @rbs return: String
  def early(entry)
    return entry["type"] if entry["type"]
    "none"
  end
end

class Page
  include Reads
end

module Fees
  extend self

  # @rbs fee: untyped
  # @rbs return: String
  def kind(fee) = fee["kind"] || "OWN"
end

include Reads

places = [Dir, 3]
p places.size
row = Marshal.load(Marshal.dump({ "kind" => "AUTO", "type" => "x", "length" => 4 }))
other = Marshal.load(Marshal.dump({ "n" => 1 }))
p kind_of(row), length_of(row), early(row)
p kind_of(other), length_of(other), early(other)
p Page.new.kind_of(row), Page.new.length_of(row), Page.new.early(other)
p Fees.kind(row), Fees.kind(other)

# the class method still answers where the value is the class
# @rbs value: untyped
def entries(value) = value["no such file at all"]
p entries(places[0]), entries(row)
