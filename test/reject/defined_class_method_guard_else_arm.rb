# spinel: reject-subclass: no class in the program defines a class method 'root'
# The else arm of `defined?(Rails.root)` is no guard of the call: a class
# method no class answers stays refused there while a definer in a method
# body might make methods at run time.
module Rails
  module HTML; end
end

class Builder
  def self.make = define_method(:hi) { :hi }
end
Builder.make

def root_or_nil = defined?(Rails.root) ? nil : Rails.root
p Builder.new.hi
p((root_or_nil rescue :raised))
