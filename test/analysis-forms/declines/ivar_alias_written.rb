# The class-body macro form declines: an instance variable holding the
# macro's Hash is read into another, which a statement left as written
# writes through, before the Hash is read.
class Foo
  def self.declare(name, **opts)
    @a = opts
    @b = @a
    @b[:skip] = true
    attr_reader(name) unless opts[:skip]
  end
  declare(:a)
end
p Foo.new.respond_to?(:a)
