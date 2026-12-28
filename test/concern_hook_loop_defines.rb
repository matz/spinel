# A loop of `define_method` in a concern's `included do` gives each method its
# own element, in each class that includes the concern.
module Hook
  def append_features(base)
    super
    base.class_eval(&@blk) if instance_variable_defined?(:@blk)
  end

  def included(base = nil, &block) = base.nil? ? @blk = block : super
end

module Stateful
  extend Hook
  included do
    %w[draft live].each { |s| define_method("#{s}?") { @state == s } }
    [:new, :old].each { |age| define_method(age) { age } }
    %w[low high].each { |level| define_method("#{level}!") { |n = 1| [level, n] } }
  end
end

class Post
  include Stateful
  def initialize = @state = "live"
end

class Page
  include Stateful
  def initialize = @state = "draft"
end

def get(object, name) = object.method(name).call
def state_of(object, name) = object.instance_variable_get(name)

[Post.new, Page.new].each do |o|
  p get(o, :draft?), get(o, :live?), o.new, o.old
  p o.low!, o.high!(2), state_of(o, "@state")
end
