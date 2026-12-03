# A boxed `[]` (here String#slice and Array#slice taken as `[]`) read as
# the operand of another call's dispatch, in a program that holds Array or
# Hash as a value: the test for a class receiver is written inside the
# enclosing dispatch's arm, after the temps that arm declares.
class Headers
  def initialize
    @h = { "len" => "12 bytes", "list" => [3, 4, 5], "map" => { 1 => 2 } }
  end

  def [](k)
    @h[k]
  end

  def length_digits
    self["len"].slice(/\d+/)
  end

  def first_of_list
    self["list"].slice(0)
  end
end

KINDS = [Array, Hash]
h = Headers.new
p h.length_digits
p h.first_of_list
k = KINDS[0]
p k[1, 2]
p KINDS[1][[[:a, 1]]]
