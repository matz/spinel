# A lazy chain held in a local and forced in a program where a boxed value can
# be an OpenStruct: `force`, `first` and `to_a` are the Lazy's own, not a
# member an OpenStruct might hold.
require "uri"
require "ostruct"

class Probe
  def self.chain
    Enumerator::Chain.new(*[[1, 2].each, nil, [3, 4].each].compact)
  end

  def self.held
    lazy = chain.lazy
    [lazy.filter { |x| x.even? }.force, lazy.map { |x| x + 1 }.first]
  end

  def self.each_way
    lazy = chain.lazy
    forced = lazy.map { |x| x * 2 }.force
    listed = lazy.reject { |x| x > 3 }.to_a
    some = lazy.select { |x| x > 1 }.first(2)
    [forced, listed, some, lazy.first]
  end
end

p Probe.held
p Probe.each_way

# an OpenStruct's member of the same name still answers
value = [OpenStruct.new(force: "strong", first: 7), 3].first
p value.force, value.first
