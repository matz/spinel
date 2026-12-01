# SizedQueue#max= through send with a splatted Array converts the element
# with its to_int on a boxed receiver, where the splatted call is the
# program's one call that converts a Three.
class Three
  def to_int = 3
end

q = [SizedQueue.new(1), 1][0]
args = [Three.new]
q.send(:max=, *args)
p q.max
