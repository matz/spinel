# The class-body macro form declines: a macro the macro calls leaves a
# statement as written that changes an Array the caller passed, which the
# caller then reads.
class Foo
  def self.inner(items)
    items << :b
    attr_reader :marker
  end
  def self.outer
    items = [:a]
    inner(items)
    attr_reader(items.last)
  end
  outer
end
f = Foo.new
f.instance_variable_set(:@b, 2)
p f.b
p f.respond_to?(:a)
