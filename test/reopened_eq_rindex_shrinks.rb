# spinel: gc-stress
# rindex reads the length again after an == that empties the Array.
class NilClass; def ==(o) = true; end
class Integer
  def ==(o)
    $a.clear if $a
    false
  end
end
$a = [1, 2, 3]
p $a.rindex(9)
$a = [1, 2, 3]
p $a.index(9)
$a = [1.5, 2, 3]
p $a.rindex(9)
$a = [[1], [2]]
p $a.rindex([5])
