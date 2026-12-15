class Opt
  def initialize(h) = (@h = h)
  def [](k) = @h[k]
  def []=(k, v)
    @h[k] = v
  end
end

o = Opt.new({ n: :succ })
p [1, 2].map(&o[:n])
o[:n] = :pred
p [1, 2].map(&o[:n])

hh = {}
hh[:n] = ARGV.empty? ? :pred : :succ
p [1, 2].map(&Opt.new(hh)[:n])

class Sub < Opt
  def initialize
    @h = { n: :pred }
  end
end

p [1, 2].map(&Sub.new[:n])

class Set1
  def initialize = (@h = {})
  def [](k) = @h[k]
  def put(k, v) = (@h[k] = v)
end

s = Set1.new
s.put(:n, :succ)
p [1, 2].map(&s[:n])

class Acc
  attr_accessor :h
  def [](k) = @h[k]
end

a = Acc.new
a.h = { n: :pred }
p [1, 2].map(&a[:n])

class Key
  def initialize(h: {}) = (@h = h)
  def [](k) = @h[k]
end

p [1, 2].map(&Key.new(h: { n: :succ })[:n])

class Ivs
  def [](k) = @h[k]
end

iv = Ivs.new
iv.instance_variable_set(:@h, { n: :pred })
p [1, 2].map(&iv[:n])

args = [{ n: :succ }]
p [1, 2].map(&Opt.new(*args)[:n])
