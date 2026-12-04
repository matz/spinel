# The class-body macro form declines: an Array argument that is self's
# instance variable's, which a literal in the call's statements would not
# be the one object of.
class Foo
  def self.build(names)
    @copy = names
    attr_reader(names.first)
  end
  def self.copy = @copy
  def self.names = @names
  @names = [:a]
  build(@names)
end
p Foo.copy
p Foo.copy.equal?(Foo.names)
