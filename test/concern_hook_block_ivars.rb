# A block that a module keeps for its `included` hook runs on the class
# that includes the module: its instance variables are the class's.

module Hooks
  def self.extended(base)
    base.instance_variable_set(:@_dependencies, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include(dep) }
      super
      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    end
  end
  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

module Flagged
  extend Hooks
  @flag = :module
  included do
    puts "included in #{self}, @flag is #{@flag.inspect}"
    @flag = 1
    [1, 2].each { |x| @flag += x }
    @names ||= []
    @names << name
    @kind = defined?(@kind) ? :again : :first
    instance_variable_set(:@literal, @flag * 2)
    @from_module = Flagged.instance_variable_get(:@flag)
    def hooked = :hooked
  end
  def self.flag = @flag
end

module Reader
  def flag = @flag
  def report = p([self, @flag, @names, @kind, @literal, @from_module])
end

class A
  extend Reader
  include Flagged
end

class B
  extend Reader
  @flag = 10
  include Flagged
  @flag += 100
end

class Below < A
end

A.report
B.report
Below.report
p A.new.hooked, Below.new.hooked
p Flagged.flag, Flagged.instance_variable_get(:@names)
