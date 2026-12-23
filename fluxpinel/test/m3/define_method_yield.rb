# Inside a block passed to define_method (or a proc/lambda), yield,
# block_given?, and super forward the lexically enclosing method's block
# while an explicit &b parameter binds the block passed to the call.

class Base
  def foo(x)
    [x, block_given? ? yield : :no_blk]
  end
end

class Sub < Base
  def self.make
    define_method(:foo) { |x| [:sub, super(x)] }
    define_method(:bar) { |x, &b| [x, block_given?, yield(x), b&.call(x)] }
    define_method(:def_arg) { |x = block_given?, &b| [x, b&.call] }
    define_method(:nested) { |x| [1].map { yield(x) } }
  end

  make { |n = 0| n + 10 }
end

s = Sub.new
p [:super_no_call_blk, s.foo(1)]
p [:super_with_call_blk, s.foo(1) { :call_blk }]
p [:bar_no_call_blk, s.bar(2)]
p [:bar_with_call_blk, s.bar(2) { |n| n * 100 }]
p [:def_arg_no_call_blk, s.def_arg]
p [:def_arg_with_call_blk, s.def_arg { :call_blk }]
p [:nested, s.nested(5)]

class SubNoDefBlk < Base
  def self.make_without_block
    define_method(:foo) { |x| [:sub, super(x)] }
    define_method(:call_only) { |&b| [block_given?, b&.call] }
    define_method(:yield_none) { yield }
  end

  make_without_block
end

s2 = SubNoDefBlk.new
p [:no_def_super, s2.foo(1) { :call_blk }]
p [:no_def_call_only, s2.call_only { :ok }, s2.call_only]
p [:no_def_yield, begin; s2.yield_none { :call_blk }; rescue => e; [e.class, e.message]; end]

# Default parameter in a Proc also sees enclosing method's block_given?
def make_proc
  proc { |x = block_given?, &b| [x, yield, b&.call] }
end
pr = make_proc { :outer }
p [:proc_def_arg, pr.call, pr.call { :inner }]

# Nonlocal return from a default parameter skips the body (including ensure)
def run_default_return
  log = []
  klass = Class.new
  def klass.mk(log)
    define_method(:f) do |x = yield|
      begin
        log << [:body, x]
      ensure
        log << :ensure
      end
    end
  end
  klass.mk(log) { return [:returned, log] }
  klass.new.f
  [:fell_through, log]
end
p [:default_return, run_default_return]
