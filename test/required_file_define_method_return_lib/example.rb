class Example
  define_method(:value) { return 42 }
  define_method(:pick) do |x|
    return :neg if x < 0
    :pos
  end
  define_singleton_method(:k) { [1, 2].each { |v| return v * 7 if v > 1 }; 0 }
end
