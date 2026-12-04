# The class-body macro form declines: a block over a copy of the macro's
# Hash (`opts.dup`) writes an Array the Hash holds, through the block's
# parameter, before the Hash is read.
class Foo
  def self.build(**opts)
    @saved = opts.dup
    @saved.each_pair { |_, v| v << :b }
    attr_reader(opts[:items].last)
  end
  build(items: [:a])
end
f = Foo.new
f.instance_variable_set(:@b, 2)
p f.b
