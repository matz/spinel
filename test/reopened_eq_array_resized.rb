# spinel: gc-stress
# Two Arrays that a member's == leaves with different lengths are unequal; the searches go by the length as it is.
class Integer
  def ==(o)
    act = $act
    $act = nil
    act.call if act
    "#{self % 3}".eql?("#{o % 3}")
  end
end
def id(x) = x
acts = [proc { $a.clear }, proc { $a.pop }, proc { $a.shift }, proc { $a << 3 }, proc { $a.unshift(8) }, proc { $a[1] = 9 }, proc {}]
acts.each do |act|
  3.times do |j|
    mk = proc { $a = [[1, 2, 3], [1, "b", 3], [1.5, 1, 3]][j]; $act = act }
    mk.call; p $a == [4, 5, 6]
    mk.call; p [4, 5, 6] == $a
    mk.call; p $a != [4, "b", 6]
    mk.call; p id($a) == id([4, "b", 6])
    mk.call; p [$a, 1] == [[4, 5, 6], 1]
    $act = nil
  end
end
