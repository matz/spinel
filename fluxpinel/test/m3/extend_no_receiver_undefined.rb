# extend with no receiver, in a class that undefines extend
def shown
  p yield
rescue NoMethodError => e
  puts e.message
end

module Hi
  def hi = "hi"
end

class Missing
  undef_method :extend
  def method_missing(name, *args) = name == :extend ? [:missing, name, args] : super
  def respond_to_missing?(name, private = false) = name == :extend || super
  def go = extend(Hi)
end
shown { m = Missing.new; [m.go, m.singleton_class.include?(Hi)] }

class Gone
  undef_method :extend
  def go = extend(Hi)
end
shown { Gone.new.go }

class Below < Gone
  def again = extend(Hi)
end
shown { Below.new.again }

class Own < Gone
  def extend(*) = :own
end
shown { Own.new.go }

Pair = Struct.new(:a) do
  undef_method :extend
  def go = extend(Hi)
end
shown { Pair.new(1).go }

class String
  undef_method :extend
  def take = extend(Hi)
end
shown { "s".take }

class Plain
  def go = extend(Hi)
end
shown { Plain.new.go.hi }

# NoMethodError#args has the arguments, also at the top level
def args
  yield
rescue NoMethodError => e
  p e.args
end
args { Gone.new.go }
args { Below.new.again }
[Array, Hash, StandardError].each do |k|
  c = Class.new(k) do
    undef_method :extend
    def go = extend(Hi)
    def blk = extend(Hi) { 1 }
  end
  args { c.new.go }
  args { c.new.blk }
end

class << self
  undef_method :extend
end
shown { extend(Hi) }
args { extend(Hi) }
args { extend(Hi) { 1 } }
p singleton_class.include?(Hi)
