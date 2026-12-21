# A concern that another module keeps as a dependency is mixed into the class by a copy of `base.include(dep)`:
# its unexpanded hook loses the included block there too, so the copy is refused.
class Module
  def attr_reader_text(*syms)
    syms.each do |sym|
      class_eval(<<-EOS, __FILE__, __LINE__ + 1)
        def self.#{sym}
          @@#{sym}
        end
      EOS
    end
  end
  alias :cattr_reader_text :attr_reader_text

  def attr_pair_text(*syms)
    attr_reader_text(*syms)
  end
end
p Module.method_defined?(:attr_reader_text), Class.new.respond_to?(:attr_pair_text)
module Listing
  def self.extended(base) = base.instance_variable_set(:@_dependencies, [])
  def append_features(base)
    @_dependencies.each { |dep| base.include(dep) }
    super
  end
end
module Concern
  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      super
      base.class_eval(&@_included_block)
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
module Base
  extend Concern
  included do
    def from_base = :from_base
  end
end
module Mid
  extend Listing
  include Base
end
class B; include Mid; end
p B.new.from_base
