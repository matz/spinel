# The class-body macro form declines: a statement left as written stores
# a read-only method's answer that may be the macro's Hash itself (`to_h`),
# and a later one writes through it before the Hash is read.
class Foo
  def self.declare(name, **opts)
    @opts = opts.to_h
    @opts[:skip_accessor] = true
    attr_reader(name) unless opts[:skip_accessor]
  end
  declare(:foo, skip_accessor: false)
end
p Foo.new.respond_to?(:foo)
