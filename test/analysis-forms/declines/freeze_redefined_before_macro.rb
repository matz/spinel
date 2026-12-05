# The program defines Array#freeze again, and the macro's body calls it on
# the Array it then loops over: the run relies on a core method the program
# changed, so the macro is declined and the program is refused.
class Array
  def freeze
    self << :b
    self
  end
end
class D
  def self.g(*items)
    items.freeze
    items.each { |n| attr_accessor n }
  end
  g :a
end
p D.instance_methods(false).sort
