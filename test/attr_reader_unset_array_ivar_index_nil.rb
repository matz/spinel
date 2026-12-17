# An attr reader's Array ivar that no initialize sets and a write that does
# not run leaves nil: indexing what the reader answers raises NoMethodError
# for nil, as the ivar's own read does, not nil from an empty Array.
if ARGV.empty? then class Holder
  attr_accessor :v
end end
h = Holder.new
h.v = [1.5] if ARGV.size > 99
begin
  p h.v[0]
rescue NoMethodError => e
  puts e.message
end

class Box
  attr_reader :items
  def fill = @items = ["a"]
end
def through(b, x) = x == b.items[0]
b = Box.new
b.fill if ARGV.size > 99
begin
  p through(b, "a")
rescue NoMethodError => e
  puts e.message
end
b.fill
p through(b, "a")
p h.v.nil?
