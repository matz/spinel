# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def label = [:wrapped, super]
end

class Example
  def label = :original

  def self.change(enabled)
    enabled && define_method(:label) { :changed }
    nil
  end

  prepend Wrapper
end

obj = Example.new
Example.change(false)
p obj.label
Example.change(true)
p obj.label
