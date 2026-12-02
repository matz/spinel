# An `inject` block a boxed receiver's dispatch runs in its builtin (Array)
# arm: a program class's own to_str, here an alias_method, is still its own.
# The block's statements took String's row and raised NoMethodError for Uri.
class Uri
  def to_s
    "uri"
  end
  alias_method :to_str, :to_s
end

class Bag
  def inject(init)
    yield init, "bag"
  end
end

def pick(list)
  list.inject(0) do |accu, x|
    value = 0
    value = x.to_str if x.respond_to?(:to_str)
    accu = value
    accu
  end
end

p pick(["s", Uri.new])
p pick([1, "t"])
p pick(Bag.new)
