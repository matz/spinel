# Statement and expression forms must guard all of the RHS.
def rhs
  puts "evaluated"
  3
end
$map = {a: 1}
$map ||= {b: rhs}
p $map
$first = :first
$first ||= :other
p $first

# The canonical slot name, including its nil test, exceeds 400 bytes.
alias $n $number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_number_0123456789abcdef_
$n ||= 0
p ($n ||= rhs)
$n &&= 4
p ($n &&= 5), $n
$empty &&= 5
p $empty
p ($items ||= (1..3).each).next

# The outer receiver's frozen check belongs to the outer store only.
class Box
  attr_accessor :item
end
box = Box.new.freeze
$nested = nil
begin
  p (box.item ||= (begin
    $nested ||= (puts "assigned"; 1)
    1
  end))
rescue FrozenError => e
  p e.class
end
p $nested

# A conditional write shares the array and preserves a skipped nil.
$target = [nil]
$source = [1]
$target &&= $source
$source << 4
p $target, $target.equal?($source)
$missing = nil
$target &&= ($missing &&= [2])
p $target, $missing
