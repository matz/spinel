# An initialize whose last statement stores nil is compiled to return
# nothing: `new` answers the object, so the untyped value of `@next = nil` is
# held nowhere and --warn-widen does not name the return (the Makefile's
# infer-test compiles this with --warn-widen).
class Node
  def initialize(v)
    @v = v
    @next = nil
  end
  def v = @v
end
p Node.new(2.5).v
