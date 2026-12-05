# A Hash subclass's initialize whose `super() { |h, k| ... }` reads self
# (an ivar, a method) in one branch of an if/else (Active Support's
# OrderedOptions/InheritableOptions shape)
class Opts < Hash
  def initialize(parent)
    @parent = parent
    if parent
      super() { |h, k| @parent[k] }
    else
      super()
    end
  end
end

class Tagged < Hash
  def initialize(tag)
    @tag = tag
    if tag
      super() { |h, k| h[k] = label(k) }
    else
      super()
    end
  end

  def label(k) = "#{@tag}:#{k}"
end

class Plain < Hash
  def initialize(base)
    @base = base
    super() { |h, k| @base * k }
  end
end

# a subclass that inherits the initialize
class Deeper < Opts; end
class Deepest < Deeper
  def label = :deepest
end

p Opts.new({ x: 1 })[:x], Opts.new(nil)[:x]
p Deeper.new({ b: 2 })[:b], Deepest.new({ c: 3 })[:c], Deeper.new(nil)[:b]
t = Tagged.new("t")
p t[:a], t.size, Tagged.new(nil)[:a]
p Plain.new(3)[4]
s = 0
200.times { |i| o = Opts.new({ i => i }); x = "x" * 64; s += o[i] }
p s
s = 0
200.times { |i| o = Deeper.new({ i => i }); x = "x" * 64; s += o[i] }
p s
