# The class-body macro form declines: an instance variable holding the
# macro's Hash, read for a scalar (`@a.size`) then into another variable
# a statement left as written writes through, before the Hash is read.
class Foo
  def self.declare(name, **opts)
    @a = opts
    @probe = @a.size
    @b = @a
    @b[:skip] = true
    attr_reader(name) unless opts[:skip]
  end
  declare(:a, skip: false)
end
p Foo.new.respond_to?(:a)
