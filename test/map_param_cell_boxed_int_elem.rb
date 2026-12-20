# A block parameter a nested block captures and the block reassigns to
# a value of another kind lives boxed: map binds each Integer element
# into it boxed.
[1].map do |i|
  begin
  rescue
    i = StandardError.new
  end
  Thread.new { i }
end.each(&:join)
r = [1, 2].map do |i|
  begin
    raise "x" if i == 2
  rescue
    i = StandardError.new
  end
  Thread.new { i }
end
p r.map(&:value)
r = [3].select { |i| i = :a if i > 9; Thread.new { i }.join; true }
p r
