# The class-body macro form declines: a splat of an Array the macro's Hash
# holds (`[*opts[:items]]`) hands on its elements, one of which a
# statement left as written writes, before the Hash is read.
class Foo
  def self.build(**opts)
    @saved = [*opts[:items]]
    @saved[0] << :b
    attr_reader(opts[:items].first.last)
  end
  build(items: [[:a]])
end
f = Foo.new
f.instance_variable_set(:@b, 2)
p f.b
