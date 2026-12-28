# flatten raises TypeError for an element whose to_ary answers no Array.
class T < Time
  def to_ary = 7
end
class O
  def to_ary = 7
end
class N
  def to_ary = nil
end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message[0, 40]}")
[T.at(0), O.new, N.new].each do |o|
  e { [0, o].flatten.size }
  e { [0, [o]].flatten(1).size }
  e { [0, [o]].flatten(2).size }
  e { [0, o].flatten(0).size }
  e { a = [0, o]; a.flatten!; a.size }
  e { [1].flat_map { o }.size }
end
