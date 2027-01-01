# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def first = [:wrapped, super]
end

class A
  prepend Wrapper
end

a = A.new
p (a.first rescue :missing)

class A
  def first = :original
  def self.change = define_method(:first) { :changed }
end

p a.first
A.change
p a.first
