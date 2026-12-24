class Foo; def count = "foo"; end
x = [Foo.new, "hello"][ARGV.size + 1]
begin
  p(x.count)
rescue NoMethodError => e
  puts "NoMethodError"
rescue => e
  puts e.class
end
