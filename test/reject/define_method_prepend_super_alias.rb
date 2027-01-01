# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def source = [:wrapped, super]
  alias label source
  def source = :other
end

class Example
  def source = :original
  def label = :original

  def self.change
    define_method(:label) { :changed }
  end

  prepend Wrapper
end

obj = Example.new
p obj.label
Example.change
p obj.label
