def source
  Enumerator.new do |y|
    y.yield(1, 2)
    y.yield
    y.yield(nil)
    y.yield([1, 2])
  end
end
p source.lazy.map { |*args| args }.to_a
p source.lazy.drop(1).take(2).map { |*args| args }.force
p source.lazy.map { |*args| args }.map { |*args| args }.force
p source.lazy.take(4).force
p source.lazy.map { |arg| arg }.force
p source.lazy.map { |arg,| arg }.force
p source.lazy.map { |(a, b)| [a, b] }.force
p source.lazy.take_while { |*args| args.length == 2 }.force
p source.lazy.drop_while { |*args| args.length == 2 }.force
p source.lazy.select { |*args| args.length == 1 }.map { |*args| args }.force
p source.lazy.with_index.map { |*args| args }.force

only_arrays = Enumerator.new { |y| y.yield(1, 2); y.yield([1, 2]) }
p only_arrays.lazy.select { |item| item.pop; item.pop; true }.map { |*args| args }.force

p (1..3).lazy.with_index.select {
  GC.start
  Array.new(3)
  true
}.map { |*args| args }.force
