# A program's own Gem::Specification.all is what the class's Enumerable methods walk.
class MySpec < Gem::Specification
  def self.all = [3, 4]
  def self.each(&) = all.each(&)
end

[MySpec, [1, 2]].each do |x|
  p x.flat_map { |v| [v, v] }
  p x.any? { |v| v == 4 }
  p x.count { |v| v > 1 }
  p x.partition { |v| v.odd? }
end
