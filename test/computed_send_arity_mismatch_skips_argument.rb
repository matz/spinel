class A; def foo(x) = x * 2; def bar; 1; end; end
class B; def foo(x) = x + 1; end
def noisy(tag); puts "arg #{tag}"; tag; end
names = %w[foo bar]
[A.new, B.new].each do |o|
  names.each do |n|
    begin
      p o.send(n, noisy(3))
    rescue Exception => e
      puts "#{o.class}##{n}: #{e.class}"
    end
  end
end
