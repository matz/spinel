class Third
  def to_r = Rational(1, 3)
end
p Rational(Third.new)
[:a, true, Object.new].each do |v|
  begin
    p Rational(v)
  rescue TypeError => e
    puts "TypeError"
  end
end
begin
  p Rational(Object.new, 2)
rescue TypeError => e
  puts "TypeError"
end
