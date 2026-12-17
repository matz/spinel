def puts(x)
  self
end
class A
  undef puts
  def test
    puts("x")
    :wrong
  rescue NoMethodError => e
    [e.name, e.args, e.receiver.equal?(self)]
  end
end
p A.new.test

class WithMissing
  undef puts
  def method_missing(name, *args) = [name, args]
  def test
    puts("y")
  end
end
p WithMissing.new.test
