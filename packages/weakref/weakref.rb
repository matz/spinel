# frozen_string_literal: true

require "delegate"

# Spinel retains the target for the lifetime of its WeakRef because the
# collector does not yet provide weak references.
class WeakRef < Delegator
  VERSION = "0.1.4"

  class RefError < ::StandardError
  end

  def initialize(orig)
    @delegate_sd_obj = orig
    # true, false and nil are kept as CRuby keeps them, in the ivar alone,
    # where weakref_alive? answers defined?'s word for it
    @immediate = case orig
                 when true, false, nil then true
                 else false
                 end
  end

  def __getobj__
    @delegate_sd_obj
  end

  # a no-op, as CRuby's: the reference is to the object given at creation
  def __setobj__(obj)
  end

  def weakref_alive?
    @immediate ? "instance-variable" : true
  end

  def ==(other)
    other.equal?(self) || @delegate_sd_obj == other
  end

  def !=(other)
    !(self == other)
  end

  def inspect
    @delegate_sd_obj.inspect
  end

  def to_s
    @delegate_sd_obj.to_s
  end
end
