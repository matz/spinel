# The two booleans share a tag. Only one has a Ruby definition.
class TrueClass
  def to_s = "yes"
end
[true, 1, false, nil].each do |v|
  m = v.method(:to_s)
  p m.source_location&.last
end
