# respond_to? on a boxed receiver asks the class's respond_to_missing? also
# where another class of the program has its own respond_to?.
class Dyn
  def respond_to_missing?(name, include_private = false)
    name.to_s.start_with?("get_") || super
  end
end
class Other
  def respond_to?(name, include_private = false)
    name == :yes || super
  end
end
xs = [Dyn.new, Other.new, 1, "s", nil]
xs.each do |d|
  p [d.respond_to?(:get_x), d.respond_to?(:yes), d.respond_to?(:to_s), d.respond_to?(:get_y, true)]
end
n = :get_z
p xs.map { |d| d.respond_to?(n) }
d = [Dyn, nil][0].new
p d.respond_to?(:get_x)
