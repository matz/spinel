# A program's own `arity` on another class (one answering nil) leaves a boxed
# Proc or Method's arity an Integer wherever it is read.
module Check
  def self.arity(given)
    raise ArgumentError, "too many" if given > 1
  end
end

class Listener
  def initialize(callback)
    @callback = callback
  end

  def notify(x)
    if @callback.arity == 1
      @callback.call(x)
    else
      @callback.call(x, x)
    end
    nil
  end

  def count
    n = @callback.arity
    n + 1
  end

  def shown
    "arity #{@callback.arity}"
  end
end

def two(a, b)
  puts "two #{a} #{b}"
end

p Check.arity(1)
listeners = [Listener.new(->(a) { puts "one #{a}" }), Listener.new(method(:two)), Listener.new(proc { |*r| puts "rest #{r.size}" })]
listeners.each_with_index do |l, i|
  l.notify(i)
  puts l.count
  puts l.shown
end
