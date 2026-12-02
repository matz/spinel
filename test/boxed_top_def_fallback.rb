# Public top-level defs (both self-free and self-reading) must serve as Object's
# fallback in boxed dispatch and public_send when another class defines the same
# name, and subclass `public :m` must widen inherited private top-level defs.

public def pm1 = :top_pm1
public def pm2 = [:pm2, self.class]
public def pm_arg(a, b = 10) = "top:#{a}:#{b}"
public def pm_opt(a = :def_a) = [:top_opt, a]
public def pm_self(a)
  block_given? ? [self.class, a, yield(a)] : [self.class, a]
end

class R
  def pm1 = :r_pm1
  def pm2 = :r_pm2
  def pm_arg(a, b = 20) = a + b
  def pm_opt(a = :r_a) = [:r_opt, a]
  def pm_self(a)
    block_given? ? [:r, a, yield(a * 2)] : [:r, a]
  end
end

def call_ps1(x) = x.public_send(:pm1)
def call_dir1(x) = x.pm1
def call_ps2(x) = x.public_send(:pm2)
def call_dir2(x) = x.pm2
def call_arg(x, v) = x.pm_arg(v)
def call_arg2(x, v) = x.pm_arg(v, 99)
def call_arg_ps(x, v) = x.public_send(:pm_arg, v)
def call_opt(x) = x.pm_opt
def call_self(x, v) = x.pm_self(v)
def call_self_blk(x, v) = x.pm_self(v) { |n| n + 1 }

[R.new, "s", 3, nil, Object.new].each do |x|
  p [:ps1, x.class, call_ps1(x)]
  p [:dir1, x.class, call_dir1(x)]
  p [:ps2, x.class, call_ps2(x)]
  p [:dir2, x.class, call_dir2(x)]
  p [:arg1, x.class, call_arg(x, 5)]
  p [:arg2, x.class, call_arg2(x, 5)]
  p [:arg_ps, x.class, call_arg_ps(x, 5)]
  p [:opt, x.class, call_opt(x)]
  p [:self1, x.class, call_self(x, 4)]
  p [:self_blk, x.class, call_self_blk(x, 4)]
end

p [:direct_pm2_str, "s".pm2]
p [:direct_pm2_int, 3.pm2]
p [:direct_pm2_main, pm2]
p [:self_main, pm_self(4)]
p [:self_main_blk, pm_self(4) { |n| n + 1 }]

# Subclass public widening of private top-level defs
def pq_plain = :top_q
def pq_self = [:top_qs, self.class]
class K
  public :pq_plain, :pq_self
end
p [:k_pq, K.new.pq_plain, K.new.pq_self]
p [:str_pq_plain, (begin; "s".pq_plain; rescue NoMethodError; :priv; end)]
p [:str_pq_self, (begin; "s".pq_self; rescue NoMethodError; :priv; end)]
