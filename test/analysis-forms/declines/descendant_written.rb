# The class-body macro form declines: a statement left as written changes
# an Array the macro's Hash holds, reached through an accessor, which the
# macro then reads.
class Foo
  def self.build(**opts)
    opts[:names] << :b
    attr_reader(opts[:names].last)
  end
  build(names: [:a])
end
f = Foo.new
f.instance_variable_set(:@b, 2)
p f.b
p f.respond_to?(:a)
