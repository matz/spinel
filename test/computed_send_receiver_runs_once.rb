# The receiver of a computed send runs once, whichever method the name picks and whatever type it has: a builtin
# written in Ruby (find, count, sum) reads it as often as any other.
class Conv
  def to_proc = proc { |x| x }
end
def said(x) = (print "."; x)

lists = [[3, 4], [5, 6], [7, 8]]
%i[find count map].each { |n| p lists.shift.send(n) { |x| x > 3 } }
p lists

lists = [[3, 4], [5, 6]]
%i[count find].each { |n| p lists.pop.public_send(n, &:odd?) }
hashes = [{ a: 1 }, { b: 2 }]
%i[find count].each { |n| p hashes.shift.send(n) { |_, v| v } }
p lists, hashes

i = 0
same = proc { |x| x }
%i[find sum min_by].each { |n| p [i += 1, 2].send(n, &same) }
p i
%i[find map].each { |n| [same, Conv.new].each { |b| p said([1, 2]).send(n, &b) } }
%i[find min_by].each { |n| p said([2, 1]).send(n, said(nil), &same) }
