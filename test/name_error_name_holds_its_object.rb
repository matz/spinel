# A NameError's name is whatever it was made with: an object of the
# program's is called through it, beside the String or Symbol a builtin's
# `name` answers and a NameError the runtime raises.
class Token
  def show = "token"
end

class Other
  def show = "other"
end

class MyErr < NameError
  def initialize(x) = super("mine", x)
end

Made = Class.new(NameError)

Base = NameError
class Aliased < Base
  def initialize(x) = super("aliased", x)
end

Pair = Struct.new(:a)

e = NameError.new("msg", Token.new)
p e.name.show
f = NoMethodError.new("m", Other.new, receiver: 1)
p f.name.show
k = [NameError].first
p k.new("x", Token.new).name.show
p MyErr.new(Other.new).name.show
p Made.new("made", Token.new).name.show
p Aliased.new(Token.new).name.show
p NameError.public_send(:new, "sent", Other.new).name.show
p NoMethodError.send(:exception, "sent", Token.new).name.show
p Pair.new(1).a
p NameError.new("plain").name.inspect

begin
  undefined_thing
rescue NameError => err
  p err.name
end
