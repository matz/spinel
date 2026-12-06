# A Proc handed to instance_exec, instance_eval or class_eval through a
# parameter runs with the receiver as self, whatever the caller handed:
# a Proc read out of an Array or held in a local, a Proc kept in a list
# and passed on as &block, a class value or an object.
class A
  def initialize = @v = 7
  def hi = "A#{@v}"
end

def run_exec(o, pr) = o.instance_exec(5, &pr)
run_exec(A.new, [proc { |x| p [x, hi] }][0])
pr = proc { |x| p [hi, @v, x] }
run_exec(A.new, pr)

def run_eval(o, pr) = o.instance_eval(&pr)
q = proc { p self.class; @v }
p run_eval(A.new, q)

def run_either(o, pr)
  if o.is_a?(Module) then o.class_eval(&pr) else o.instance_eval(&pr) end
end
run_either(Object, proc { p self })
run_either(A.new, proc { p @v })

def run_block(o, &pr)
  if o.is_a?(Module) then o.class_eval(&pr) else o.instance_eval(&pr) end
end
run_block(A) { p self }
run_block(A.new) { p hi }

def on_class(o, pr) = o.class_eval(&pr)
on_class(A, proc { p self })
def exec_class(o, pr) = o.class_exec(3, &pr)
exec_class(A, proc { |x| p [self, x] })

def any_eval(o, &pr) = o.class_eval(&pr)
any_eval(A) { |c| p c }
p(any_eval(Comparable) { 42 })
begin
  any_eval(A.new) { p 1 }
rescue NoMethodError => e
  p e.message
end
begin
  any_eval(nil) { p 1 }
rescue NoMethodError => e
  p e.message
end

module Hooks
  @loaded = Hash.new { |h, k| h[k] = [] }
  @blocks = Hash.new { |h, k| h[k] = [] }
  def self.on_load(name, &block)
    @blocks[name] << block
    @loaded[name].each { |base| execute_hook(base, &block) }
  end
  def self.run_load_hooks(name, base)
    @loaded[name] << base
    @blocks[name].each { |b| execute_hook(base, &b) }
  end
  def self.execute_hook(base, &block)
    base.instance_exec(&block)
  end
end
Hooks.on_load(:x) { p hi }
Hooks.run_load_hooks(:x, A.new)
Hooks.on_load(:x) { p hi.size }
