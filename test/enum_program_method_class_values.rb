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
p Gem::Specification.grep(/x/)
p Gem::Specification.grep_v(/x/)
p Gem::Specification.minmax
p Gem::Specification.minmax_by { |s| s.name }
p Gem::Specification.cycle.first(2)
p Gem::Specification.chain([1], [2]).to_a
p Gem::Specification.chunk { |s| s }.to_a
p Gem::Specification.chunk_while { |a, b| a == b }.to_a
p Gem::Specification.compact
p Gem::Specification.each_cons(2).to_a
p Gem::Specification.each_entry.to_a
p Gem::Specification.each_slice(2).to_a
p Gem::Specification.reverse_each.to_a
p Gem::Specification.slice_after { |s| s }.to_a
p Gem::Specification.slice_before(1).to_a
p Gem::Specification.slice_when { |a, b| a }.to_a
p Gem::Specification.slice_after(nil).to_a
p Gem::Specification.slice_after(:__sp_absent).to_a
p Gem::Specification.slice_before(:__sp_absent).to_a
[
  -> { Gem::Specification.slice_before(1) { |s| s } },
  -> { Gem::Specification.slice_after(1) { |s| s } },
  -> { Gem::Specification.slice_after(:__sp_absent) { |s| s } },
  -> { Gem::Specification.slice_before(:__sp_absent) { |s| s } },
  -> { Gem::Specification.slice_after(1, 2) },
  -> { Gem::Specification.slice_before(1, 2) { |s| s } },
  -> { Gem::Specification.slice_after },
  -> { Gem::Specification.slice_before },
].each do |l|
  l.call
rescue ArgumentError => e
  p e.message
end
