# A define_singleton_method of the program's own at the top level, or in an included module, called on self
def define_singleton_method(name, &b) = [name, b.call]
class ViaObject
  def run = define_singleton_method(:to_s) { 8 }
end
p ViaObject.new.run
