module Other
  def other_m = :other
end

module SubPub
  def foo = :pub
end

class Random
  include Other
  private def foo = :own
  include SubPub
end

def call_foo(x)
  x.foo
end

r = [Random.new(1), 2][ARGV.size]
begin
  p [:before_pub, call_foo(r)]
rescue NoMethodError
  p [:before_pub, :no_method]
end

class Random
  public :foo
end
