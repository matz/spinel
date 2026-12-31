class String
  def to_ary = nil
end

"z".each_char do |_tail|
  *, _tail = _tail
  p _tail
end

class String
  def to_ary(v) = 0
end
