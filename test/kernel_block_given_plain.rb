# Layer 1 cplan_kernel_block_given_plain: bare and self.block_given? must only
# fold or emit the Kernel#block_given? test when Kernel#block_given? actually
# answers (not on BasicObject blank slates, overridden/undefined chains, wrong
# arity, or side-effecting &blk arguments).
$log = []

class Blank < BasicObject
  def f; block_given?; end
  def fb; block_given? {}; end
  def g; block_given? ? :yes : :no; end
  def h; self.block_given? ? :yes : :no; end
end

class BlankWithKernel < BasicObject
  include ::Kernel
  def f; block_given?; end
  def g; block_given? ? :yes : :no; end
end

class BlankMM < BasicObject
  def method_missing(m, *a); [:mm, m]; end
  def f; block_given?; end
  def g; block_given? ? :yes : :no; end
end

class Over
  def block_given?; $log << :over; :custom; end
  def f; block_given?; end
  def g; block_given? ? :yes : :no; end
  def h; self.block_given? ? :yes : :no; end
  def i; :ok if block_given? || true; end
end

class Undef
  undef_method :block_given?
  def f; block_given?; end
  def fb; block_given? {}; end
  def g; block_given? ? :yes : :no; end
  def h; self.block_given?; end
end

class Normal
  def f; block_given?; end
  def g; block_given? ? :yes : :no; end
  def h; self.block_given? ? :yes : :no; end
  def sn; self&.block_given?; end
  def arg_err; block_given?(1) ? :yes : :no; end
  def side_blk; block_given?(&($log << :blk_arg; nil)) ? :yes : :no; end
end

b = Blank.new
begin; p [:blank_f, b.f]; rescue NoMethodError => e; p [:blank_f, e.class, e.name]; end
begin; p [:blank_fb_lit, b.fb]; rescue NoMethodError => e; p [:blank_fb_lit, e.class, e.name]; end
begin; p [:blank_g, b.g]; rescue NoMethodError => e; p [:blank_g, e.class, e.name]; end
begin; p [:blank_h, b.h]; rescue NoMethodError => e; p [:blank_h, e.class, e.name]; end
begin; p [:blank_fb, b.f {}]; rescue NoMethodError => e; p [:blank_fb, e.class, e.name]; end

bk = BlankWithKernel.new
p [:bk, bk.f, bk.f {}, bk.g, bk.g {}]

bm = BlankMM.new
p [:bm, bm.f, bm.g]

ov = Over.new
p [:over, ov.f, ov.g, ov.h, ov.i]

un = Undef.new
begin; p [:undef_f, un.f]; rescue NoMethodError => e; p [:undef_f, e.class, e.name]; end
begin; p [:undef_fb, un.fb]; rescue NoMethodError => e; p [:undef_fb, e.class, e.name]; end
begin; p [:undef_g, un.g]; rescue NoMethodError => e; p [:undef_g, e.class, e.name]; end
begin; p [:undef_h, un.h]; rescue NoMethodError => e; p [:undef_h, e.class, e.name]; end

p [:top_self, self.block_given? ? :yes : :no]
p [:nil_sn, nil.instance_eval { self&.block_given? }]

nm = Normal.new
p [:norm, nm.f, nm.f {}, nm.g, nm.g {}, nm.h, nm.h {}, nm.sn, nm.sn {}]
begin; p [:pub_send, nm.public_send(:block_given?)]; rescue NoMethodError => e; p [:pub_send, e.class, e.name]; end
begin; p [:arg_err, nm.arg_err]; rescue ArgumentError => e; p [:arg_err, e.class]; end
p [:side_blk, nm.side_blk]
p [:log, $log]
