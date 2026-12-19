class Base
  def run(a = p(:default))
    p a
  end
end
class Derived < Base
  def run
    super(&(p(:effect); nil))
  end
end
Derived.new.run

class Parent
  def run(a = (@state = 2), b)
    yield if block_given?
    p b
  end
end
class Child < Parent
  def run
    @state = 1
    marker = 0
    super(@state, &(marker = 1; nil))
    p marker
  end
end
Child.new.run
