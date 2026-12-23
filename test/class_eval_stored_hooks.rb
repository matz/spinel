# class_eval, module_eval, class_exec and module_exec of a Proc read from a
# list of hooks (ActiveSupport.on_load), on a class known only at run time
class A
  X = 1
  def self.go = 7
  def self.reg(x) = (@reg = x)
  def self.reg_value = @reg
end

class B
  X = 2
  def self.go = 8
  def self.reg(x) = (@reg = x)
  def self.reg_value = @reg
end

module Hooks
  @hooks = Hash.new { |h, k| h[k] = [] }
  @loaded = Hash.new { |h, k| h[k] = [] }
  def self.on_load(name, &block)
    @loaded[name].each { |base| base.class_eval(&block) }
    @hooks[name] << block
  end
  def self.run(name, base)
    @loaded[name] << base
    @hooks[name].each { |hook| base.class_eval(&hook) }
  end
  def self.run_exec(name, base, *args) = @hooks[name].map { |hook| base.module_exec(*args, &hook) }
end

count = 0
Hooks.on_load(:a) { @seen = count += 1; puts "#{self} #{go} #{@seen}" }
Hooks.on_load(:a) { reg(go * 10) }
Hooks.run(:a, A)
Hooks.run(:a, B)
p A.reg_value, B.reg_value, count
Hooks.on_load(:a) { |base| puts "late #{name} #{base.equal?(self)}" }
p A.instance_variable_get(:@seen), B.instance_variable_get(:@seen)

Hooks.on_load(:b) { |x, y = 5| [name, x, y] }
Hooks.on_load(:b) { |*r| r.size }
p Hooks.run_exec(:b, A, 1), Hooks.run_exec(:b, B, 1, 2)

# the other values a list may hold: a Method, a lambda, a Symbol, nil
def say(k, n = 2) = puts("say #{k} #{n}")
say(1)
MIXED = [method(:say), ->(k) { puts "lambda #{k} #{self}" }, -> { 1 }, :name, proc { |a, b| p a, b, self }, nil, 5]
def try(base, hook)
  p base.class_eval(&hook)
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
MIXED.each { |h| try(A, h) }

# instance_eval hands its receiver to a Method, whatever the receiver is
def ieval(o, h) = o.instance_eval(&h)
[A, 7, "s", nil].each { |o| ieval(o, MIXED[0]) }

# a receiver that is a class at one call and an object at another
def either(o, h)
  p o.class_eval(&h)
rescue NoMethodError => e
  puts e.message
end
KEEP = [proc { self.class }]
[A, Hooks, A.new, 3, nil].each { |o| either(o, KEEP[0]) }

# one list run on a class and on an object
class Both
  def initialize = @v = 7
  def hi = "object #{@v}"
  def self.hi = "class"
end
BOTH = [proc { puts hi }, proc { p self.class }]
def on_class(k) = BOTH.each { |h| k.class_eval(&h) }
def on_object(o) = BOTH.each { |h| o.instance_eval(&h) }
on_class(Both)
on_object(Both.new)
