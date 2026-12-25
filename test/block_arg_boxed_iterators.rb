# times, upto, downto, step and scan on a boxed receiver run a callable given as `&b`
show = proc { |z| p z }
[2, 1.5, "ab"].each do |x|
  case x
  when Integer
    p x.times(&show), x.upto(3, &show), x.downto(1, &show), x.step(6, 2, &show)
  when Float
    p x.step(3, &show), x.step(by: 1, to: 3, &show)
  when String
    p x.upto("ad", &show), x.scan(/./, &show), x.scan("a", &show)
  end
end

# the pattern's groups come as one Array, which a proc spreads
["abab", 1].each do |x|
  next if x == 1
  x.scan(/(a)(b)/, &proc { |a, b| p [a, b, $~[0]] })
  x.scan(/(a)(b)/, &lambda { |a| p a })
end

# a Method, a Symbol, an object with to_proc, a lambda of another arity
class Conv
  def to_proc = proc { |z| p [:conv, z] }
end
conv = Conv.new
[2, "a"].each do |x|
  next if x == "a"
  x.times(&method(:p))
  p x.times(&:to_s)
  x.upto(3, &conv)
  begin
    x.times(&lambda { |a, b| p [a, b] })
  rescue ArgumentError => e
    puts e.message
  end
end

# with nil, or none given to the method, the call is the blockless one
def scan_with(x, &b) = x.scan(/a/, &b)
def scan_anon(x, &) = x.scan(/a/, &)
def step_with(x, &b) = x.step(5, 2, &b)
none = ARGV.empty? ? nil : show
["aa", 1].each do |x|
  if x == 1
    p x.times(&none).class, x.upto(3, &none).to_a, x.step(4, &none).to_a
    p step_with(x), step_with(x) { |z| p z }
  else
    p x.scan(/a/, &none)
    p scan_with(x), scan_with(x) { |z| p z }
    p scan_anon(x), scan_anon(x) { |z| p z }
  end
end

# the argument runs before the block argument, and a missing method still raises
def lim = (puts "lim"; 3)
def blk = (puts "blk"; proc { |z| p z })
def first_one(x)
  b = proc { |z| return z if z == 1 }
  x.times(&b)
  :none
end
[2, nil, "a"].each do |x|
  if x == 2
    x.upto(lim, &blk)
    p first_one(x)
  end
  p x&.times(&show)
rescue NoMethodError => e
  puts e.message
end

# a method with an iterator in each branch, its body run in place for a literal block
def by_class(x, &b)
  x.is_a?(String) ? x.scan(/./, &b) : x.upto(2, &b)
end
[1, "ab"].each { |x| by_class(x) { |z| p z } }
got = []
[1, "ab"].each { |x| by_class(x) { |z| got << z } }
p got
[1, "ab"].each { |x| by_class(x) { |z| p z; break } }
def by_pattern(x, &b)
  yield 9
  x.is_a?(String) ? x.scan("a", &b) : x.times(&b)
end
[1, "aba"].each { |x| by_pattern(x) { |z| p z } }
[1, "aba"].each { |x| by_pattern(x) { |z| puts "<#{z}>" } }
