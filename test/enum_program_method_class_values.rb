# spinel: not-cruby -- Gem::Specification is an empty registry in a compiled program
module Enumerable
  def minimum(key) = map(&key).min
end

def pick(x) = x.minimum(:abs)

p pick([3, -1])
p pick({ 1 => -2 }.keys)
p Gem::Specification.map { |s| s.name }
p Gem::Specification.select { |s| s.name == "x" }
p Gem::Specification.find { |s| s.name == "x" }
p Gem::Specification.to_a
p Gem::Specification.first
p Gem::Specification.count
p Gem::Specification.include?(1)
p Gem::Specification.each_with_index.to_a
