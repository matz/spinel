class Mm
  def method_missing(n, *a) = n == :to_a ? [:mm] : super
end
a = [Mm.new].map { |v| [*v] }
p a.flatten.map(&:class)
x = Mm.new
p [*x]
