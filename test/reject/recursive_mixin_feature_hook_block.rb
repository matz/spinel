# spinel: reject-unsupported: recursive mixin feature hook
module Concern
  def append_features(base)
    super
    base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
  end
  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end
module Feature
  extend Concern
  included do
    include Feature
  end
end
class First
  include Feature
end
