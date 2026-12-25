# spinel: gc-stress
# delete where a Symbol's == replaces the Array: an Integer member asks it too.
class Symbol
  def ==(o)
    $a.replace($r) if $r
    false
  end
end
$r = [7, 8]
$a = [1, "a", nil, 2, :b, 3]
p $a.delete(:zz), $a
$r = []
$a = [1, "a", nil, 2, :b, 3]
p $a.delete(:zz), $a
$r = [:zz, 1, 2, 3, 4, 5, 6]
$a = [1, "a", nil, 2, :b, 3]
p $a.delete(:zz), $a
$r = nil
$a = [1, :b, :zz]
p $a.delete(:zz), $a, $a.delete(:q)
