module Included
  def label = [:included]
end
class WithInclude
  include Included
  def label
    # Expose an incorrect return to this body without recursing indefinitely.
    return [:reentered] if @inside
    @inside = true
    super + [:first]
  end
end
p WithInclude.new.label
class WithInclude
  def label = super + [:second]
end
p WithInclude.new.label
module Inner
  def label = super + [:inner]
end
module Outer
  def label = super + [:outer]
end
class WithPrepend
  prepend Inner
  prepend Outer
  def label = [:first]
end
p WithPrepend.new.label
class WithPrepend
  def label = [:second]
end
p WithPrepend.new.label
