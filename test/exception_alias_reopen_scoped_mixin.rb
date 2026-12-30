# Scoped and nested constant alias reopenings of builtin exceptions, rooted
# alias reopenings, and modules mixed into aliased builtin classes lower
# instance variables to the builtin ivar table while leaving unrelated nested
# classes untouched.
module Scoped
  E = ArgumentError
end

class Scoped::E
  def message = @message
  def set_msg(v) = (@message = v)
end

module Nested
  T = TypeError
  class T
    def tag = @tag
    def set_tag(v) = (@tag = v)
  end
end

module Shadow
  class String
    def initialize(x) = (@x = x)
    def x = @x
  end
end

E2 = RuntimeError
module Rooted
  class ::E2
    def note = @note
    def set_note(v) = (@note = v)
  end
end

module Mix
  def get_m = @message
  def set_m2(v) = (@message = v)
end

class Scoped::E
  include Mix
end

p(begin; raise "z"; rescue => e; e.message; end)
p(begin; raise ArgumentError, "arg"; rescue => e; e.message; end)

ae = ArgumentError.new("a")
ae.set_msg("scoped")
p ae.message
ae.set_m2("mixed")
p ae.get_m

te = TypeError.new("t")
te.set_tag("nested")
p [te.message, te.tag]

re = RuntimeError.new("r")
re.set_note("rooted")
p [re.message, re.note]

p Shadow::String.new(42).x
