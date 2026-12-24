class Foo; def first(*a); "foo"; end; end
def pick(i); i == 0 ? "hello" : (i == 1 ? [1, 2, 3] : 42); end
3.times do |i|
  x = pick(i)
  begin
    p x.first(1)
  rescue NoMethodError
    puts "NoMethodError"
  end
end
p Foo.new.first(2)
