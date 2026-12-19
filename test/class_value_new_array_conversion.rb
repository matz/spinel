class ConvertedArray
  def to_ary
    p :ary
    [1, 2]
  end
  def to_int
    4
  end
end
class Count
  def to_ary
    p :nil
    nil
  end
  def to_int
    p :int
    2
  end
end
[Array].each do |k|
  p k.new(3.0, **{})
  p k.new(Count.new, **{}) { |i| i + 1 }
  p k.new(ConvertedArray.new, **{})
  p k.new(Count.new, :fill, **{})
end

class BadArray
  def to_ary = 42
end
class BadCount
  def to_int = :no
end
[Array].each do |k|
  [BadArray.new, BadCount.new, -1.5, "1", nil].each do |x|
    begin
      p k.new(x, **{})
    rescue TypeError, ArgumentError => e
      p e.message
    end
  end
end
