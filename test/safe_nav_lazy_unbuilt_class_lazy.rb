# A lazy chain on a value that may be an Array or nil fuses as it does in a
# program with no lazy of its own, where the only class that defines lazy is
# never made: its method is no arm the value can reach.
def arr(f) = f ? [3, 1, 2] : nil
[false, true].each do |f|
  a = arr(f)
  p a&.lazy&.take(2)&.to_a
  p a&.lazy&.map { _1 * 2 }&.first(2)
end
class Other
  def lazy
  end
end
