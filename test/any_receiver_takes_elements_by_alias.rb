# The elements of an argument put into a receiver whose class is not shown by an
# alias of a builtin, a method of a reopened class, and a send of a computed
# name.

class AeA
  def v = :a
end
class AeB
  def v = :b
end
class Array; alias add_all concat; end
class Array; alias_method :take_all, :replace; end
class Array; def absorb(o) = o.each { |x| self << x }; end
class Array; def absorb(o) = concat(o); end
class Array; def absorb(o) = push(*o); end
module AeAb; def absorb(o) = concat(o); end
class Array; include AeAb; end
class Hash; alias mm merge!; end
class Array
  def ae_grow = self << AeB.new
  def ae_push = push(AeB.new)
  def ae_put = self[0] = AeB.new
  def ae_me = self
end
module AeGrow
  def ae_mod = push(AeB.new)
end
class Array
  include AeGrow
end
class Object
  def ae_obj = push(AeB.new)
end
# (nothing shows the class of a value read back)
$unknown = Marshal.load(Marshal.dump(3))

def t_alias_concat
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.add_all(b)
  p r.last.v, kept.last.v
end
t_alias_concat
def t_alias_method
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.take_all(b)
  p r.last.v, kept.last.v
end
t_alias_method
def t_reopen_self
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.absorb(b)
  p r.last.v, kept.last.v
end
t_reopen_self
def t_reopen_concat
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.absorb(b)
  p r.last.v, kept.last.v
end
t_reopen_concat
def t_reopen_push
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.absorb(b)
  p r.last.v, kept.last.v
end
t_reopen_push
def t_mod_absorb
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.absorb(b)
  p r.last.v, kept.last.v
end
t_mod_absorb
def t_h_alias
  o = { z: AeB.new }
  kept = { k: AeA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.mm(o)
  p h[:z].v, kept[:z].v
end
t_h_alias
def t_send_dyn
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.send([:concat, :replace][ARGV.size], b)
  p r.last.v, kept.last.v
end
t_send_dyn
def t_psend_dyn
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.public_send(%w[concat replace][ARGV.size], b)
  p r.last.v, kept.last.v
end
t_psend_dyn
def t_send_lit
  b = [AeB.new]
  kept = [AeA.new, AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.send(:concat, b)
  p r.last.v, kept.last.v
end
t_send_lit
def t_h_send
  o = { z: AeB.new }
  kept = { k: AeA.new }
  h = $unknown
  h = kept if ARGV.empty?
  h.send([:merge!, :replace][ARGV.size], o)
  p h[:z].v, kept[:z].v
end
t_h_send
def t_self_append
  kept = [AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.ae_grow
  p kept.last.v
end
t_self_append
def t_self_append_known
  kept = [AeA.new]
  r = [kept, 3][ARGV.size]
  r.ae_grow
  p kept.last.v
end
t_self_append_known
def t_self_push
  kept = [AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.ae_push
  p kept.last.v
end
t_self_push
def t_self_push_known
  kept = [AeA.new]
  r = [kept, 3][ARGV.size]
  r.ae_push
  p kept.last.v
end
t_self_push_known
def t_self_put
  kept = [AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.ae_put
  p kept.last.v
end
t_self_put
def t_self_put_known
  kept = [AeA.new]
  r = [kept, 3][ARGV.size]
  r.ae_put
  p kept.last.v
end
t_self_put_known
def t_self_answered
  kept = [AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.ae_me << AeB.new
  p kept.last.v
end
t_self_answered
def t_self_answered_known
  kept = [AeA.new]
  r = [kept, 3][ARGV.size]
  r.ae_me << AeB.new
  p kept.last.v
end
t_self_answered_known
def t_self_module
  kept = [AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.ae_mod
  p kept.last.v
end
t_self_module
def t_self_module_known
  kept = [AeA.new]
  r = [kept, 3][ARGV.size]
  r.ae_mod
  p kept.last.v
end
t_self_module_known
def t_self_object
  kept = [AeA.new]
  r = $unknown
  r = kept if ARGV.empty?
  r.ae_obj
  p kept.last.v
end
t_self_object
def t_self_object_known
  kept = [AeA.new]
  r = [kept, 3][ARGV.size]
  r.ae_obj
  p kept.last.v
end
t_self_object_known
