# What a block, a proc or an assignment gives a receiver whose class is not
# shown: map!, fill, a multiple assignment's target, an operator's, a store of a
# block run on it. An object of another class put there answers with its own
# method.

class AkA
  def v = :a
end
class AkB
  def v = :b
end
def ak_make(x) = AkB.new
# (nothing shows the class of a value read back)
$unknown = Marshal.load(Marshal.dump(3))

def t_fill_blk
  b = [AkB.new]
  kept = [AkA.new, AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.fill { b[0] }
  p r[0].v, kept[0].v
end
t_fill_blk
def t_map_bang
  b = [AkB.new]
  kept = [AkA.new, AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.map! { |x| b[0] }
  p r.last.v, kept.last.v
end
t_map_bang
def t_swap
  b = [AkB.new]
  kept = [AkA.new, AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r[0], r[1] = b[0], b[0]
  p r[1].v, kept[1].v
end
t_swap
def t_multi
  b = [AkB.new]
  kept = [AkA.new, AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r[0], x = *b
  p r[0].v, kept[0].v
end
t_multi
def t_ie
  b = [AkB.new]
  kept = [AkA.new, AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.instance_exec(b) { |o| concat(o) }
  p r.last.v, kept.last.v
end
t_ie
def t_ie2
  b = [AkB.new]
  kept = [AkA.new, AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.instance_eval { concat(b) }
  p r.last.v, kept.last.v
end
t_ie2
def t_h_tv
  o = { z: AkB.new }
  kept = { k: AkA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.transform_values! { |_| o[:z] }
  p h[:k].v, kept[:k].v
end
t_h_tv
def t_orw
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r[1] ||= AkB.new
  p kept[1].v
end
t_orw
def t_opw
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r[0] &&= AkB.new
  p kept[0].v
end
t_opw
def t_self_exec
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.instance_eval { self << AkB.new }
  p kept.last.v
end
t_self_exec
def t_self_exec2
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.instance_exec(AkB.new) { |x| self[0] = x }
  p kept.last.v
end
t_self_exec2
def t_self_exec3
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.instance_eval { map! { AkB.new } }
  p kept.last.v
end
t_self_exec3
def t_mapproc
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  pr = proc { AkB.new }
  r.map!(&pr)
  p kept.last.v
end
t_mapproc
def t_fillproc
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  pr = proc { AkB.new }
  r.fill(&pr)
  p kept.last.v
end
t_fillproc
def t_mapmeth
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.map!(&method(:ak_make))
  p kept.last.v
end
t_mapmeth
def t_collect
  kept = [AkA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.collect! { |x| AkB.new }
  p kept.last.v
end
t_collect
def t_flatten
  kept = [AkA.new, [AkB.new]]
  r = $unknown
  r = kept if ARGV.empty?
  r.flatten!
  p kept.last.v
end
t_flatten
