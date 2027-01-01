# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def label = [:saved, super]
  alias saved label
  def label = [:current, super]
end

class Example
  def label = :original
  def saved = :original

  def self.change
    define_method(:label) { :changed }
  end

  prepend Wrapper
end

obj = Example.new
p obj.saved, obj.label
Example.change
p obj.saved, obj.label
