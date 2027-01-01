class String
  def to_ary
    p :convert
    self == "z" ? nil : [2]
  end
end

"z1".each_char do |_tail|
  *, _tail = _tail
  p _tail, _tail.to_s
end

"1".each_char do |source|
  "x".each_char do |_tail|
    *, _tail = source
    p(_tail ||= "fallback")
  end
end

class String
  def to_ary(v) = 0
end

p proc { |_x, _x = 7| _x = _x + 1; _x }.call(1)
p proc { |_x, (_x, _y)| _x = _x + 1; _x }.call(1, [2, 3])
