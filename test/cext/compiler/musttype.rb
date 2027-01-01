require_relative "musttype"
class Convertible
  private
  def to_str = "taken"
end

class Wrong
  def to_str = 7
end

class Empty
  def to_str = nil
end

["ready", Convertible.new, Wrong.new, Empty.new, Object.new, 1, nil, false].each do |v|
  p MustType.string(v)
rescue TypeError => e
  p e.message
end

[[1], nil, Object.new].each do |v|
  p MustType.array(v)
rescue TypeError => e
  p e.message
end
