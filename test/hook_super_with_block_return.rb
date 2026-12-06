# `super` in an included, extended or prepended hook answers nil, so the
# hook can answer a Proc in one branch and call super in the other
# (ActiveSupport::Concern#included stores its block this way).
module Concern
  def included(base = nil, &block)
    if base.nil?
      @included_block = block
    else
      super
    end
  end

  def extended(base = nil, &block)
    base.nil? ? (@extended_block = block) : super
  end

  def prepended(base = nil, &block)
    return (@prepended_block = block) if base.nil?
    super
  end

  def stored = [@included_block, @extended_block, @prepended_block].map { |b| b && b.call }
end

module Feature
  extend Concern
  included { :inc }
  extended { :ext }
  prepended { :pre }
  def hi = "hi"
end

class A
  include Feature
end

p Feature.stored
p A.new.hi
p Feature.included(Class.new)
p Feature.extended(Class.new)
p Feature.prepended(Class.new)
