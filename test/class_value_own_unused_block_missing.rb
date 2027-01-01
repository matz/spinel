# The same call reaching a method_missing, which is handed the block.
class Own
  def self.first(&b) = [:own, b.call(1)]
end

class Ghost
  def method_missing(name, *args, &b) = [name, args, b&.call(7)]
  def respond_to_missing?(*) = true
end

def first_of(x)
  x.first { |v| v + 10 }
end

p first_of([3, 4])
p first_of(Own)
p first_of(Ghost.new)
