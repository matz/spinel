p Enumerator.new { |y| (y << 1).yield(2, 3) }.to_a
p Enumerator.new { |y| z = y << 1; z << 2 }.to_a
p Enumerator.new { |y| p (y << "a").equal?(y); y << "b" }.to_a
p Enumerator.new { |y| y.yield(*nil) }.map { |*items| items }

[[], [1], [1, 2]].each do |args|
  begin
    p Enumerator.new { |y| y.<<(*args) }.to_a
  rescue ArgumentError => error
    p error.message
  end
end

begin
  p Enumerator.new { |y| y.<<(p(:first), p(:second)) }.to_a
rescue ArgumentError => error
  p error.message
end
p Enumerator.new { |y| y.yield(1, *false, 3) }.to_a
p Enumerator.new { |y| y.yield(*(1..2)) }.to_a
p Enumerator.new { |y| y.<<(p(:arg), &(p :block; nil)) }.to_a
begin
  p Enumerator.new { |y| y.<<(1, 2, &false) }.to_a
rescue TypeError => error
  p error.class
end
[[], [2], [2, 3]].each do |args|
  begin
    p Enumerator.new { |y| (y << 1).<<(*args) }.to_a
  rescue ArgumentError => error
    p error.class
  end
end
