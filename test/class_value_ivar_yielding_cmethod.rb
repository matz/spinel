# A Class value held in an ivar (the top level's here, whose pseudo-class is
# registered after the class facts were solved) calling a yielding class
# method through the boxed slot: a block, a forwarded proc, a slot that may
# be the class or an Array, and a class with no such method (NoMethodError).
class K
  class << self
    def each
      yield 1
      yield 2
    end
  end
end
class J
  def self.each
    yield 3
  end
end
class N; end
@k = K
@k.each { |x| p x }
@j = J
@j.each { |x| p x }
@m = [K, [7, 8]][ARGV.size]
@m.each { |x| p x }
@a = [[7, 8], K][ARGV.size]
@a.each { |x| p x }
pr = proc { |x| p [:pr, x] }
@a.each(&pr)
@k.each(&pr)
@n = N
begin
  @n.each { |x| p x }
rescue NoMethodError => e
  puts e.message
end
begin
  @n.each(&pr)
rescue NoMethodError => e
  puts e.message
end
