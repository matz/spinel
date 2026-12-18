# spinel: reject-unsupported: super in a reopened is_a? or instance_of? of a class held by value
class Range
  def is_a?(k) = ($never ? super : false)
end
p (1..2).is_a?(Range)
