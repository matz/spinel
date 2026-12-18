# spinel: reject-subclass: no class in the program defines a class method 'root'
# `defined?(Rails.root)` asks Rails.respond_to?(:root), and a program's own
# respond_to? may answer yes where no method is: the then arm is no guard of
# the call there, which stays refused while a definer in a method body might
# make methods at run time.
module Rails
  def self.respond_to?(name, include_all = false) = true
end

class Builder
  def self.make = define_method(:hi) { :hi }
end
Builder.make

p(defined?(Rails.root) ? Rails.root : :fallback)
