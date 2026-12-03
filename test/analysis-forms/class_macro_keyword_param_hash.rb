# A class-body macro's named keyword parameter holding a Hash a kept
# statement reads: written once as a local where the call stands, as a
# `**kwargs` Hash is.
class Foo
  def self.declare(options: {})
    @options = options
    attr_reader(options[:name])
  end
  def self.options = @options
  declare(options: {name: :foo})
end
f = Foo.new
f.instance_variable_set(:@foo, 1)
p f.foo
p Foo.options
