# Ignored blocks on dup/clone route through the copy wrapper (running
# initialize_dup/initialize_clone, keeping frozen/singleton state, and not
# clobbering ivars set in the hook), and dropping an ignored block on a class
# method from super does not restart program method lookup.

# 1. Reopened Array/Hash/String/Time dup/clone with ignored block
$hooks = []
class Array
  def initialize_dup(orig)
    $hooks << [:ary_dup, orig]
    @tag = :from_dup
    super
  end
  def initialize_clone(orig, freeze: nil)
    $hooks << [:ary_clone, orig, freeze]
    @tag = :from_clone
    super
  end
end
class Hash
  def initialize_dup(orig)
    $hooks << [:hash_dup, orig]
    super
  end
end
class String
  def initialize_clone(orig, freeze: nil)
    $hooks << [:str_clone, orig, freeze]
    super
  end
end

a = [1, 2]
a.instance_variable_set(:@tag, :orig)
a.freeze
ad = a.dup { :ignored }
ac = a.clone { :ignored }
ac_un = a.clone(freeze: false) { :ignored }
p ary_tags: [ad.instance_variable_get(:@tag), ac.instance_variable_get(:@tag), ac_un.instance_variable_get(:@tag)]
p ary_frozen: [ad.frozen?, ac.frozen?, ac_un.frozen?]

h = { x: 1 }.freeze
hd = h.dup { :ignored }
hc = h.clone { :ignored }
p hash_frozen: [hd.frozen?, hc.frozen?]

s = +"hi"
def s.mark = :marked
sc = s.clone { :ignored }
p str_clone: [sc, sc.mark]
p hooks: $hooks

# 2. Prepended class-method wrapper forwarding an ignored block via super
$sqrt_calls = 0
module SqrtWrap
  def sqrt(n, &block)
    $sqrt_calls += 1
    super
  end
end
Integer.singleton_class.prepend(SqrtWrap)
r1 = Integer.sqrt(9) { 1 }
c1 = $sqrt_calls
r2 = Integer.sqrt(16)
c2 = $sqrt_calls
p sqrt_wrap: [r1, c1, r2, c2]

$base_calls = 0
module BaseWrap
  def basename(path, &block)
    $base_calls += 1
    super
  end
end
File.singleton_class.prepend(BaseWrap)
b1 = File.basename("/a/b/c.rb") { 1 }
bc1 = $base_calls
p base_wrap: [b1, bc1]

# 3. Class method handled by Object/Module fallback (not fx_class_core) with ignored block
$tos_calls = 0
module TosWrap
  def to_s(&block)
    $tos_calls += 1
    super
  end
end
class SampleClass
  singleton_class.prepend(TosWrap)
end
ts = SampleClass.to_s { 1 }
p tos_wrap: [ts, $tos_calls]
