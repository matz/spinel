# Guarded `alias_method ... unless method_defined?` folds past a
# LazyLoadHooks-style registry whose `execute_hook` calls `class_eval(&block)`
# and `instance_eval(&block)` with blocks provably Proc or nil, and past an
# uninstantiated helper class whose `to_h` calls `Object#try` (public_send).
module Hooks
  def on_load(name, options = {}, &block)
    @loaded[name].each { |base| execute_hook(name, base, options, block) }
    @load_hooks[name] << [block, options]
  end

  def run_load_hooks(name, base = Object)
    @loaded[name] << base
    @load_hooks[name].each { |hook, options| execute_hook(name, base, options, hook) }
  end

  private
    def execute_hook(name, base, options, block)
      if options[:yield]
        block.call(base)
      elsif base.is_a?(Module)
        base.class_eval(&block)
      else
        base.instance_eval(&block)
      end
    end
end

module Framework
  @load_hooks = Hash.new { |h, k| h[k] = [] }
  @loaded = Hash.new { |h, k| h[k] = [] }
  extend Hooks
end

module Asserts
  def assert_operator(o1, op, o2) = puts(o1.__send__(op, o2) ? "ok" : "FAIL #{op}")
end

class Object
  def try(*args, &block)
    if args.empty? && block_given?
      instance_eval(&block)
    elsif respond_to?(args.first)
      public_send(args.first, &block)
    end
  end
end

class Converter
  def initialize(v) = @v = v
  def to_h = @v.try(:empty?) ? {} : { v: @v }
end

class BaseTest
  include Asserts
  @order = nil
  class << self
    attr_accessor :order
  end
end

Framework.on_load(:base_test) { self.order = :random }
Framework.run_load_hooks(:base_test, BaseTest)

class HW < Hash
  alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)
  alias_method :regular_update, :update unless method_defined?(:regular_update)

  def []=(k, v)
    regular_writer(k.to_s, v)
  end

  def update(other, &block)
    if other.is_a?(HW)
      regular_update(other, &block)
    else
      other.each_pair { |k, v| regular_writer(k.to_s, v) }
    end
    self
  end
end

h = HW.new
h[:a] = 1
g = HW.new
g[:a] = 4
g[:b] = 2
h.update(g) { |_k, o, n| o + n }
p BaseTest.order
p h
BaseTest.new.assert_operator(3, :>, 2)
