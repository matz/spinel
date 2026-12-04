# A Hash a class-body macro passes to a macro it calls, which a statement
# left as written there stores in self's instance variable: the caller's
# later write through the variable makes its Hash unknown, so the guard
# reading it is left as written and runs where the call stands.
class Foo
  def self.inner(h) = (@opts = h)
  def self.outer(**kw)
    inner(kw)
    @opts[:skip] = true
    attr_reader :foo unless kw[:skip]
  end
  outer
end
p Foo.new.respond_to?(:foo)
