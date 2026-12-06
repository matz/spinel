# spinel: reject-unsupported: Object#singleton_class is not supported by AOT compilation
# ... where singleton_class.define_method takes a name no reading of the program follows.
class Conf
  def self.make(n) = singleton_class.define_method(n) { 1 }
end
Conf.make(ARGV.first || "tag")
p Conf.name
