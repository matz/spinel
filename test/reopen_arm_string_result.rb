# The reopening returns the argument itself. An alias made before the
# override still takes the builtin route, even beside a different receiver.
class Array
  alias original_first first
  def first = self[1]
end

class Hash
  def first = self[:label]
end

class Other
  def first = 27
end

s = +"label"
a = ["before", s]
p a.original_first
[a, {label: s}, Other.new].each do |obj|
  result = obj.first
  p result.equal?(s)
  result << "!" if result.is_a?(String)
end
p s, a.original_first
