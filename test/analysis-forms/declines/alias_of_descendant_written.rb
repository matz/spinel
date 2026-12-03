# The class-body macro form declines: a statement left as written changes
# an Array the macro's Hash holds through a local that holds it too, and
# the Hash is then read.
class Foo
  def self.build(**opts)
    arr = opts[:names]
    arr << :b
    attr_reader(opts[:names].last)
  end
  build(names: [:a])
end
f = Foo.new
f.instance_variable_set(:@b, 2)
p f.b
p f.respond_to?(:a)
