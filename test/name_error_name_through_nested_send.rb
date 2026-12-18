# A NameError made through a send of a send of new, raised and rescued,
# keeps the object it was made with as its name. No other construction in
# the program hands its name on, so only this one can.
class Token
  def show = "token"
end

begin
  raise NameError.public_send(:send, :new, "nested", Token.new)
rescue NameError => err
  p err.name.show
end
