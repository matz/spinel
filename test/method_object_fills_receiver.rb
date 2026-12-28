# A Method of a container's own method, and the Symbol inject or a block is
# given, put what they are called with into the container: an object of another
# class that comes in that way answers with its own method.

class MfA
  def v = :a
end
class MfB
  def v = :b
end
# (nothing shows the class of a value read back)
$unknown = Marshal.load(Marshal.dump(3))

def t_call
  a = [MfA.new]
  a.method(:concat).call([MfB.new])
  p a.last.v
  h = { k: MfA.new }
  h.method(:store).call(:z, MfB.new)
  p h[:z].v
end
t_call
def t_any
  kept = [MfA.new]
  a = $unknown
  a = kept if ARGV.empty?
  m = a.method(:push)
  m.call(MfB.new)
  p a.last.v, kept.last.v
  b = $unknown
  b = [MfA.new] if ARGV.empty?
  b.public_method(:unshift).(MfB.new)
  p b.first.v
  c = $unknown
  c = [MfA.new] if ARGV.empty?
  c.method(:<<)[MfB.new]
  p c.last.v
end
t_any
def t_computed
  kept = [MfA.new]
  a = $unknown
  a = kept if ARGV.empty?
  a.method([:concat, :replace][ARGV.size]).call([MfB.new])
  p a.last.v, kept.last.v
end
t_computed
def t_block
  kept = [MfA.new]
  a = $unknown
  a = kept if ARGV.empty?
  [MfB.new].each(&a.method(:push))
  p a.last.v, kept.last.v
  b = $unknown
  b = [MfA.new] if ARGV.empty?
  [[MfB.new]].each(&b.method(:concat))
  p b.last.v
end
t_block
def t_proc
  kept = [MfA.new]
  a = $unknown
  a = kept if ARGV.empty?
  pr = a.method(:push).to_proc
  pr.call(MfB.new)
  p a.last.v, kept.last.v
  b = $unknown
  b = [MfA.new] if ARGV.empty?
  p b.method(:push).curry(1)[MfB.new].last.v
end
t_proc
def t_bind
  kept = [MfA.new]
  a = $unknown
  a = kept if ARGV.empty?
  Array.instance_method(:concat).bind(a).call([MfB.new])
  p a.last.v, kept.last.v
  b = $unknown
  b = [MfA.new] if ARGV.empty?
  Array.instance_method(:push).bind_call(b, MfB.new)
  p b.last.v
end
t_bind
def t_answer
  kept = [MfA.new, MfB.new]
  a = $unknown
  a = kept if ARGV.empty?
  p a.method(:last).call.v
  p a.method(:pop).unbind.bind(a).call.v
end
t_answer
def t_inject
  kept = [MfA.new]
  a = $unknown
  a = kept if ARGV.empty?
  [MfB.new].inject(a, :<<)
  p a.last.v, kept.last.v
  b = $unknown
  b = [MfA.new] if ARGV.empty?
  [[MfB.new]].reduce(b, :concat)
  p b.last.v
  c = [[MfA.new], [MfB.new]]
  p c.inject(:concat).last.v
  p c[0].last.v
  d = [[MfA.new], [MfB.new]]
  d.inject(&:concat)
  p d[0].last.v
end
t_inject
def t_with_object
  kept = [MfA.new]
  z = $unknown
  z = kept if ARGV.empty?
  q = [[MfB.new]]
  q.each_with_object(z, &:concat)
  p q[0].last.v
end
t_with_object
