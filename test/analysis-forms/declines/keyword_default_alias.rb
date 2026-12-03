# The class-body macro form declines: a keyword default naming a parameter
# before it (`b: a`), two names of one Hash kept statements read, which two
# literals would not be.
class Foo
  def self.build(a:, b: a)
    @left = a
    @right = b
    attr_reader(a[:name])
  end
  def self.same = @left.equal?(@right)
  build(a: {name: :x})
end
p Foo.same
