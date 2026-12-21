class Class
  def who(x = self)
    [self, x]
  end
end
class A; end
k = ARGV.empty? ? String : A
p k.who
p k.who(Integer)
p [String, A, Integer].map { |klass| klass.who }
