# The answer of y.yield in Enumerator::Lazy.new's block, where nothing takes the values but the walk
p(Enumerator::Lazy.new([1]) do |y, v|
  y << :fallback unless y.yield(v)
end.to_a)
p Enumerator::Lazy.new([1]) { |y, v| y << y.yield(v) }.to_a
p Enumerator::Lazy.new([1, 2]) { |y, v| p y.yield(v) }.first(2)
p Enumerator::Lazy.new([1, 2]) { |y, v| p y.yield(v) }.each { |x| x + 5 }.class
Enumerator::Lazy.new([1, 2]) { |y, v| p y.yield(v) }.force
p Enumerator::Lazy.new([1, 2]) { |y, v| p y.yield(v) }.include?(2)
