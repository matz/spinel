# Runtime visibility words across method bodies, loops, branches, and reflection:
# 1. Method-body public_send against later top-level visibility words (single and toggling)
class Foo
  def sec = :ok
  def go = public_send(:sec)
end

f = Foo.new
p [:b1_before, f.go]
class Foo; private :sec; end
p [:b1_after_priv, (f.go rescue :err)]
class Foo; public :sec; end
p [:b1_after_pub, f.go]

class Bar
  def hidden = :bar_ok
  def call_hidden = public_send(:hidden)
end

b = Bar.new
p [:b1_single_before, b.call_hidden]
class Bar; private :hidden; end
p [:b1_single_after, (b.call_hidden rescue :bar_err)]

class Baz
  def cond = :baz_ok
  def call_cond = public_send(:cond)
end

z = Baz.new
p [:b1_cond_before, z.call_cond]
if ARGV.empty?
  class Baz; private :cond; end
end
p [:b1_cond_after, (z.call_cond rescue :baz_err)]

# 2. Bare public_send on main singleton method and top-level def with visibility word in loop
def self.secret = :s
i = 0
while i < 2
  p [:b2_main_sg, i, (public_send(:secret) rescue :r)]
  class << self; private :secret; end
  i += 1
end

def top_fn = :t
public :top_fn
k = 0
while k < 2
  p [:b2_top_def, k, (public_send(:top_fn) rescue :r_top)]
  private :top_fn
  k += 1
end

public def top_yield
  yield :ran
end
y_i = 0
while y_i < 2
  p [:b2_top_yield, y_i, (begin; public_send(:top_yield) { |v| [:blk, v] }; rescue NoMethodError; :r_y; end)]
  private :top_yield
  y_i += 1
end

# 3. Kernel, Object, and user-module reflection with visibility words in loops and branches
module Kernel; def kz = 1; end
j = 0
while j < 2
  p [:b3_kernel_loop, j, Kernel.public_method_defined?(:kz), Kernel.private_method_defined?(:kz), Object.public_method_defined?(:kz)]
  module Kernel; private :kz; end
  j += 1
end

module Kernel; def ky = 2; end
p [:b3_kernel_if_before, Kernel.public_method_defined?(:ky)]
if ARGV.empty?
  module Kernel; private :ky; end
end
p [:b3_kernel_if_after, Kernel.public_method_defined?(:ky)]

module Kernel
  def ks = 4
  def ka = 5
  def kv = 6
end
kept = if ARGV.empty?
  module Kernel
    private :kv
    :kept_val
  end
end
if ARGV.empty?
  module Kernel
    private "ks"
    private [:ka]
  end
end
p [:b3_kernel_str_arr, kept, Kernel.public_method_defined?(:kv), Object.public_method_defined?(:kv),
   Kernel.public_method_defined?(:ks), Object.public_method_defined?(:ks),
   Kernel.public_method_defined?(:ka), Object.public_method_defined?(:ka)]

module UserMod; def um = 3; end
m = 0
while m < 2
  p [:b3_mod_loop, m, UserMod.public_method_defined?(:um), UserMod.private_method_defined?(:um)]
  module UserMod; private :um; end
  m += 1
end

# A visibility-gated user method sharing a builtin name must not prevent
# dynamic send splat length dispatch from reaching the builtin arm.
class VisFirst
  def first(n = 1) = [:vf, n]
  private :first if ARGV.empty?
end
def vis_dyn(o, m, *a) = o.send(m, *a)
def vis_pub_first(o, *a) = o.public_send(:first, *a)
p [:b4_dyn_first, vis_dyn([3, 1], :first), vis_dyn([3, 1, 4], :first, 2), vis_dyn(VisFirst.new, :first, 4)]
p [:b4_pub_first, begin; vis_pub_first(VisFirst.new, 2); :ok; rescue NoMethodError; :err; end]

# A nested `module Kernel` body that raises before its visibility word must not
# run the Object mirror ahead of the raise.
module Kernel; def kr_order = 1; end
begin
  if ARGV.empty?
    module Kernel
      raise "stop" if ARGV.empty?
      private :kr_order
    end
  end
rescue RuntimeError
end
p [:b5_kr_raise, Kernel.public_method_defined?(:kr_order), Object.public_method_defined?(:kr_order)]

# Conditionally protected yielding main singleton method must be refused by
# public_send with a "protected method" message.
def self.prot_y = [:py, yield]
k = 0
while k < 2
  p [:b6_prot_y, k, begin; public_send(:prot_y) { :ran }; rescue NoMethodError => e; e.message.start_with?("protected method 'prot_y'") ? :prot_err : e.message; end]
  class << self
    protected :prot_y
  end
  k += 1
end

# Nested `module Kernel` visibility word with mixed hoisted + non-hoisted names
# must only mirror the hoisted Kernel names onto Object, leaving Object's own
# public override unchanged while preserving the module body's return value.
class Object
  def srand(*a) = :obj_srand
end
module Kernel
  def kr_mix = :mix
end
mix_ret = if ARGV.empty?
  module Kernel
    private :kr_mix, :srand
    :mix_ok
  end
end
p [:b7_kr_mix, mix_ret, Kernel.public_method_defined?(:kr_mix), Object.public_method_defined?(:kr_mix), Object.public_method_defined?(:srand), Object.new.public_send(:srand)]
