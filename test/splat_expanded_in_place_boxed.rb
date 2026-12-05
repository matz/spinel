# A `*` operand of a call on a boxed receiver (one read out of a mixed
# Array) is expanded where it stands, so a change a later argument makes to
# the Array is not among the arguments, as in CRuby: for a method of the
# program's and for a builtin's, with and without keywords after it.
class K
  def m(*a, **kw) = [a, kw]
end
class L
  def m(*a, **kw) = a.size + kw.size
end
arr = [1]
list = [K.new, L.new]
p list[0].m(*arr, (arr << 7; 2))
arr = [1]
h = { x: 1 }
p list[0].m(*arr, (arr << 7; 2), **h, y: (h[:x] = 9))
arr = [1]
p list[0].m(0, *arr, (arr.push(8, 9); 3))
arr = [1]
objs = [[0], "s"]
p objs[0].push(*arr, (arr << 7; 2))
p arr
arr = [1]
p objs[0].concat(*[arr], (arr << 7; [2]))
