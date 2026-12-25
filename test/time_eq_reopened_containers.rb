# A program's Time#== is the one Array and Hash compare two Times by.
class Time
  def ==(o) = o.is_a?(Time) && year == o.year
end
a, b = Time.at(0), Time.at(1)
p [a].include?(b), [a].index(b), [a, a].count(b), [a, 1].include?(b)
p [a] == [b], {k: a} == {k: b}
x = [a]
x.delete(b)
p x.size, a == b

# the walk of two Arrays reads the other's length at each step
class Time
  def ==(o)
    $shrink.pop if $shrink
    o.is_a?(Time)
  end
end
y = [a, a, a]
$shrink = [b, b, b]
p y == $shrink, $shrink.size
