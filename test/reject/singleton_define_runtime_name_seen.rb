# spinel: reject-unsupported: Object#singleton_class is not supported by AOT compilation
# ... where singleton_class.define_method by a name the run gives may define a name the program asks about.
class Conf
  def self.make(n) = singleton_class.define_method("#{n}_default") { 1 }
end
Conf.make(:color)
p Conf.respond_to?(:color_default)
