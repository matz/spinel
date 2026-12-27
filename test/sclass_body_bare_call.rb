# A call with no receiver in a `class << self` body is made on the singleton
# class, which lacks the methods of the class itself.
class Base
  def self.inherited_x = :base
end

module K
  def self.x = :outer
  class << self
    def x = 0
    def y = x
    attr_accessor :w

    p((x rescue :nox))
    p((w rescue :nox))
    p((self.x rescue :nox))
    p((send(:x) rescue :nox))
    p((__send__(:x) rescue :nox))
    p((public_send(:x) rescue :nox))
    p((method(:x) rescue :nox))
    p respond_to?(:x)
    p defined?(x)
    p((x(1) rescue :nox))
    if (x rescue false) then p :found end
    z = 5
    p z
    p self
    p to_s
    p name
  end
end

class Sub < Base
  class << self
    begin
      inherited_x
    rescue NameError => e
      p e.class, e.name, e.message
    end
    begin
      inherited_x()
    rescue NoMethodError => e
      p e.class, e.message
    end
  end
end

p K.y
p K.x
p Sub.inherited_x

def helper(a) = a + 1

class M
  class << self
    def two = 2
    p helper(1)
  end
end
p M.two

# A method the body gives the singleton class itself is found

class N
  class << self
    def self.dq = 6
    p dq
    p respond_to?(:dq), send(:dq), method(:dq).call
    class << self
      def nq = 7
    end
    p nq
  end
end

# the exception holds the arguments
class A
  def self.m(*a) = a
  class << self
    begin
      m(7, "a")
    rescue NoMethodError => e
      p e.args, e.name
    end
  end
end

# a send's name is no argument of the method
class B
  def self.m(*a) = a
  class << self
    begin
      send(:m, 7)
    rescue NoMethodError => e
      p e.args, e.name
    end
    begin
      __send__(:m)
    rescue NoMethodError => e
      p e.args
    end
    begin
      public_send(:m, 8, "b")
    rescue NoMethodError => e
      p e.args
    end
  end
end
