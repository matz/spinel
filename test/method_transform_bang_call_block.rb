# hash.method(:transform_values!).call { } runs
# the block in place, on a typed Hash and on Hashes of different kinds.
class Flash
  def merge(other)
  end
end
def interrupt(items)
  items.method(:transform_values!).call { |item| item[:type] == 1 ? item.merge(status: 2) : item }
end
interrupt({ 1 => { type: 3 } })
p interrupt({ "a" => { type: 1 }, "b" => { type: 3, at: "x" } })

def bump(h) = h.method(:transform_values!).call { |v| v + "!" }
p bump({ "a" => "b" })
p bump({ "c" => "d" }).class
