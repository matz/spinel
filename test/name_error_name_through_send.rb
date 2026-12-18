# A NameError made through a send of new or exception, or through a
# constant that shadows a builtin's name, keeps the object it was made with
# as its name (with no subclass of NameError in the program, which would
# make it any value).
class Token
  def show = "token"
end

class Other
  def show = "other"
end

module N
  String = NameError
end

p NameError.public_send(:new, "sent", Token.new).name.show
p NoMethodError.send(:exception, "sent", Other.new).name.show
p NameError.__send__("new", "sent", Token.new).name.show
p N::String.new("shadowed", Other.new).name.show

begin
  raise NameError.public_send(:send, :new, "nested", Token.new)
rescue NameError => err
  p err.name.show
end
