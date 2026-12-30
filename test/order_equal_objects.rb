class Item
end

class Same
  def ==(other)
    $asked += 1
    true
  end
end

item = Item.new
p [item, item].min.equal?(item)
p [item, item].sort.size
p [false, false].max
p [true, true].min(1)
p [nil, nil].sort
p [{a: 1}, {a: 1}].min
$asked = 0
p [Same.new, Same.new].sort.size
p $asked

begin
  [true, false].sort
rescue ArgumentError => e
  p e.class
end
begin
  [item, Item.new].max
rescue ArgumentError => e
  p e.class
end

def minimum(a)
  a.min.nil?
rescue ArgumentError
  :error
end
p minimum([nil, Same.new])
p minimum([Same.new, nil])
