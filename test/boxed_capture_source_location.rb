# The forwarding wrapper keeps the source of the definition it captured.
def custom(x) = x
class Own
  def custom(x) = x
  def self.custom(x) = x
end

[Object.new, 7, Own.new, Own].each do |v|
  m = v.method(:custom)
  p File.basename(m.source_location[0]), m.source_location[1]
  p v.method(:custom).source_location[1]
end

v = [7, Object.new][0]
held = v.method(:custom)
def custom(x) = x + 1
p held.source_location[1], v.method(:custom).source_location[1]
