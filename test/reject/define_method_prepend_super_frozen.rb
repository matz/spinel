# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def label = [:wrapped, super]
end

class Example
  def label = :original

  def self.change
    define_method(:label) { :changed }
    nil
  end

  prepend Wrapper
  class_eval "Example.freeze"
end

obj = Example.new
p obj.label

begin
  Example.change
rescue FrozenError
  puts "frozen"
end

p obj.label
