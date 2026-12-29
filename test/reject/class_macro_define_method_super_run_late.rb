# A class body's macro whose block calls super() with the parameter, and a call of it the class body does not hold:
# the method would need an environment for each class.
class Base
  def self.opt(o)
    define_method(:opt) { super() + [o] }
  end
  def opt = [0]
end
class One < Base
  opt 1
end
class Two < Base; end
Two.opt(ARGV.size + 5)
p One.new.opt, Two.new.opt
