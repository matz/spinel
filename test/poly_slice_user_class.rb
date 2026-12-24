class Foo; def slice(a); "foo#{a}"; end; end
def pick(i); i == 0 ? "hello" : (i == 1 ? [1, 2, 3] : 42); end
3.times do |i|
  x = pick(i)
  begin
    p x.slice(1)
  rescue NoMethodError => e
    puts "NoMethodError"
  end
end
p Foo.new.slice(2)
