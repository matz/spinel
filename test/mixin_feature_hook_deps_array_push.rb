# Overridden Array#unshift and Array#<< prevent publishing dependency notes
# or emitting a synthetic super mixin.

module ArrayPushPrep
  def self.extended(base)
    base.instance_variable_set(:@_ap_prep, [])
  end
  def prepend_features(base)
    if base.instance_variable_defined?(:@_ap_prep)
      base.instance_variable_get(:@_ap_prep).unshift(self)
      false
    else
      return false if base < self
      @_ap_prep.each { |dep| base.prepend(dep) }
      super
    end
  end
end

module ArrayPushInc
  def self.extended(base)
    base.instance_variable_set(:@_ap_inc, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_ap_inc)
      base.instance_variable_get(:@_ap_inc) << self
      false
    else
      return false if base < self
      @_ap_inc.each { |dep| base.include(dep) }
      super
    end
  end
end

module ApPrepDep
  extend ArrayPushPrep
  def tag = :dep
end

module ApIncDep
  extend ArrayPushInc
end

class Array
  def unshift(*) = self
  def <<(*) = self
end

module ApPrepMid
  extend ArrayPushPrep
  prepend ApPrepDep
end

module ApIncMid
  extend ArrayPushInc
  include ApIncDep
end

class ApPrepA
  prepend ApPrepMid
  def tag = :c
end

class ApIncA
  include ApIncMid
end

p ApPrepA.new.tag, ApPrepA < ApPrepDep, ApPrepMid < ApPrepDep
p ApIncA < ApIncDep, ApIncMid < ApIncDep, ApIncA < ApIncMid
