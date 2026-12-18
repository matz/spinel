# Empty keyword splats disappear, while the block and positional
# arguments still reach the selected constructor.
empty = {}
identity = proc { |i| i }
[String].each { |k| p k.new("abc", **nil, &identity) }
[Array].each { |k| p k.new(3, **empty, &identity) }
[Object].each { |k| p k.new(**empty, &identity).class }
default = proc { |h, key| key }
[Hash].each do |k|
  p k.new(9, **empty).default
  p k.new(capacity: 3, &default)[:missing]
  p k.new(7, capacity: 4).default
  begin
    p k.new(other: 1)
  rescue ArgumentError => e
    p e.message
  end
  begin
    p k.new(capacity: nil)
  rescue TypeError => e
    p e.message
  end
end

class Capacity
  def to_int
    p :converted
    3
  end
end
[Hash, String].each do |k|
  begin
    k.new(1, 2, capacity: Capacity.new)
  rescue ArgumentError => e
    p e.message
  end
  begin
    k.new(capacity: Capacity.new, a: 1, b: 2)
  rescue ArgumentError => e
    p e.message
  end
end
[String].each do |k|
  p k.new("x", capacity: Capacity.new)
  begin
    k.new("x", capacity: Capacity.new, encoding: "bad")
  rescue ArgumentError => e
    p e.message
  end
end
