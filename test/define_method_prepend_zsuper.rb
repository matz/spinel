module W
  def value(x) = super
end
class E
  def value(x) = x + 1
  def self.change
    define_method(:value) { |x| x + 2 }
    nil
  end
  prepend W
end
o = E.new
p o.value(3)
E.change
p o.value(3)
