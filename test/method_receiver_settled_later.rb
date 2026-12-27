# A Method captured from a receiver whose type the analysis settles after
# the capture is made: the Method takes the receiver as it settled.
class Item
  attr_reader :tags
  def initialize(tags) = @tags = tags
end

class Store
  def initialize = @items = [Item.new(["x", "y"]), Item.new(["y"])]
  def tags = @items.flat_map { |i| i.tags }
end

def tag_counts(store)
  h = {}
  r = store.tags.method(:each).call { |t| h[t] = (h[t] || 0) + 1 }
  [r, h]
end
p tag_counts(Store.new)
