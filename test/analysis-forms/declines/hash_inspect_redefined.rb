# The class-body macro form declines: the inspect of an Array holding a
# Hash in a program that redefines Hash#inspect.
class Hash
  def inspect = "alternate"
end
class Foo
  def self.build(list)
    attr_reader("#{list}".include?("alternate") ? :alt : :plain)
  end
  build([{a: 1}])
end
f = Foo.new
f.instance_variable_set(:@alt, 1)
p f.alt
