# spinel: gc-stress
# rindex ends where an == leaves the Array shorter than the index.
class Integer
  def ==(o)
    $a.pop(2) if $a.size > 3
    o.to_s.eql?(to_s)
  end
end
$a = [1, 2, 3, 4, 5]
p $a.rindex("2"), $a
$a = [1, 2, 3, 4, "x"]
p $a.rindex("2"), $a
$a = [1, 2, 3, 4, 5]
p $a.rindex(2), $a
$a = [1, 2, 3, 4]
p $a.rindex("2"), $a
[1, 2, 3, 4, 5].each { |x| $a = [1, 2, 3, 4, 5, 6]; print $a.rindex(x.to_s).inspect, " " }
puts
