class Class
  def name(x = 3) = "clsname#{x}"
end
class Foo; end
p Foo.name(1)
begin
  p String.name(1)
rescue ArgumentError => e
  puts "ArgumentError #{e.message}"
end
