class Opt
  def initialize(h) = (@h = h)
  def [](k) = @h[k]
end

class Pick
  attr_reader :names

  def initialize(names)
    @names = names
  end

  def first_name = @names.first
end

o = Opt.new({ by: :upcase, n: :succ })
p [1, 2].map(&o[:n])
p %w[a b].map(&o[:by])
h = { n: :succ }
p [1, 2].map(&h[:n])
pk = Pick.new([:to_s])
p [1, 2].map(&pk.first_name)
