class Needle
  def to_str = "needle"
  def ==(other) = other == "needle"
end
words = ["keep", "needle"]
a = [words, 0][ARGV.size]
a[3] = "needle"
p a
p a.delete(nil), a
p a.delete(Needle.new), words
a[2] = "needle"
a.freeze
[1, nil, Needle.new].each do |key|
  begin
    p a.delete(key)
  rescue FrozenError => e
    p e.class
  end
end
p words

# Equality can empty the array before delete finishes compacting it.
class ClearingKey
  def initialize(array, answer)
    @array = array
    @answer = answer
  end
  def to_str = "x"
  def ==(other)
    @array.clear
    @answer
  end
end

[false, true].each do |answer|
  words = ["x"]
  array = [words, 0][ARGV.size]
  key = ClearingKey.new(array, answer)
  result = array.delete(key)
  p result.equal?(key), result.nil?, array
end
