# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def label = super(&Example.change)
end

class Example
  def label = :original

  def self.change
    define_method(:label) { :changed }
    -> {}
  end

  prepend Wrapper
end

p Example.new.label
Example.change
p Example.new.label
