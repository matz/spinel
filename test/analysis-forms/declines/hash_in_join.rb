# The class-body macro form declines: Array#join over an element that is a
# Hash (Hash#to_s spells it).
class Foo
  def self.build(list)
    attr_reader(list.join.empty? ? :empty : :full)
  end
  build([{a: 1}])
end
f = Foo.new
f.instance_variable_set(:@full, 1)
p f.full
