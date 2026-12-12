# Visibility change on Array#each prevents unrolling the dependency loop.

module ArrayVisConcern
  def self.extended(base)
    base.instance_variable_set(:@_av_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_av_deps)
      base.instance_variable_get(:@_av_deps) << self
      false
    else
      return false if base < self
      @_av_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end

module ArrayVisDep
  extend ArrayVisConcern
  module ClassMethods
    def av_dep_cm = :av_dep_cm
  end
end

module ArrayVisMid
  extend ArrayVisConcern
  include ArrayVisDep
  module ClassMethods
    def av_mid_cm = :av_mid_cm
  end
end

class Array
  private :each
end

class ArrayVisA
  begin
    include ArrayVisMid
  rescue NoMethodError
  end
end

p ArrayVisA.respond_to?(:av_dep_cm), ArrayVisA.respond_to?(:av_mid_cm)
