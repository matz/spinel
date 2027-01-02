# Lazy.new written alone in the class, with no other Lazy in the program
class Enumerator::Lazy
  def self.build
    Lazy.new([1]) { |y, v| y << v }
  end
end
p Enumerator::Lazy.build.to_a
