# find_index with `&b` where b is a value that is nil at run time answers
# the Enumerator the blockless call does, and a Proc is the block.
def pick(flag) = flag ? proc { |x| x > 1 } : nil
[false, true].each do |flag|
  b = pick(flag)
  r = [1, 2, 3].find_index(&b)
  p r.class
  p r.next if r.is_a?(Enumerator)
  p (1..4).find_index(&b).class
end
b = pick(false)
e = [5, 6, 7].find_index(&b)
p e.next
p [1, 2, 3].find_index(2)
