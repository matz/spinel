# Lazy written alone in `class ::Enumerator::Lazy`
class ::Enumerator::Lazy
  def doubled = Lazy.new(self) { |y, v| y << v * 2 }
end
p Enumerator::Lazy.new([1, 2]) { |y, v| y << v }.doubled.to_a
