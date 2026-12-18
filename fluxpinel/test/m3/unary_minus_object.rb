# -@ on an object of a class that does not define it: NoMethodError, as for
# the other operators. A number negates.
class Foo; end
o = Foo.new
[:-@, :+@, :~, :abs, :%, :<<, :/, :-, :+].each do |m|
  begin
    o.__send__(m)
    puts "#{m}: accepted"
  rescue NoMethodError => e
    puts "#{m}: NoMethodError"
  rescue => e
    puts "#{m}: #{e.class}: #{e.message}"
  end
end
begin
  -o
rescue NoMethodError => e
  puts "unary: #{e.message}"
rescue => e
  puts "unary: #{e.class}: #{e.message}"
end
p(-3, -2.5, -(2**70), -Rational(1, 2), -Complex(1, 2))
