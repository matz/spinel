# In a feature hook self is the module: a receiverless call that answers about self
# (name, const_defined?, instance_variable_defined?) and an ivar are the module's.

module Feature
  @mark = :m
  @seen = []
  def self.note(base) = @seen << base
  def self.seen = @seen
  def self.append_features(base)
    puts name
    p instance_variable_defined?(:@mark), instance_variable_defined?(:@none)
    p instance_variable_get(:@mark)
    p const_defined?(:Inner), ancestors.first, self
    note(base)
    super
  end
  module Inner; end
  def foo = :foo
end

module Stamp
  def prepend_features(base)
    puts "#{name} before #{base.name}"
    instance_variable_set(:@last, base)
    super
  end
  def last = @last
end

module Loud
  extend Stamp
  def foo = [:loud, super]
end

class A
  include Feature
  prepend Loud
end

p Feature.seen, Loud.last
p A.new.foo
