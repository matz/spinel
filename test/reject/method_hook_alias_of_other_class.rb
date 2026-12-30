# A class method that is no hook, beside another class that aliases a method
# of the same name as its hook: its define_method by a computed name is refused
class Other
  class << self
    def hook(n) = nil
    alias method_added hook
  end
end
$pre = "w"
class K
  def self.hook(n)
    return if n.to_s.sum.zero?
    r = define_method("#{$pre}_#{n}") { 1 }
    p r
  end
  def w_x = 1
  hook(:w_x)
end
p K.new.w_x
