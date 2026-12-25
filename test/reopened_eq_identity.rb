# spinel: gc-stress
# The same Integer is equal in a container without a call of the program's ==;
# another one is what that == answers.
$calls = 0
class Integer
  def ==(o)
    $calls += 1
    true
  end
end
def show(v) = puts("#{v.inspect} #{$calls}")
def member(a, x) = a.include?(x)
def drop(a, x) = [a.delete(x), a]

show([1, 2] == [1, 2])
show([1, 2] == [1, 3])
show([1, 2] == [1])
show([1, 2].include?(2))
show([1, 2].include?(9))
show([5, 6].index(6))
show([5, 6].rindex(9))
show([5, 6].count(9))
show({ k: 1 } == { k: 2 })
show({ "k" => 1 } == { "k" => 2 })
show({ 1 => 1 } == { 1 => 2 })
show({ 1 => 1 } == { 2 => 1 })
show({ k: 1 }.value?(2))
show({ k: 1 }.key(2))
show({ 1 => 2 }[3])
[[1, 2], [1.5], [:a], [nil, 1]].each do |a|
  show(member(a, 9))
  show(member(a, nil))
  show(drop(a.dup, 7))
end
P = Struct.new(:x, :y)
show(P.new(1, 2) == P.new(1, 2))
show(P.new(1, 2) == P.new(3, 4))
show([P.new(1, 2)].index(P.new(1, 5)))
