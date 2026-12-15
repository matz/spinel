# Exception#full_message as CRuby's error printer writes it: the first
# frame (or, for an exception never raised, the place the call stands), the
# detailed message, and the keywords highlight: and order:
class MyE < StandardError; end
class Shout < StandardError
  def message = "loud"
end

e = MyE.new("pp")
p e.full_message
def in_method(x) = x.full_message
p in_method(e)
p [1].map { e.full_message }
p e.full_message(highlight: true)
p e.full_message(highlight: false, order: :bottom)
p e.full_message(highlight: true, order: :bottom)
p e.full_message(highlight: nil, order: nil)
p e.full_message(order: :top)
p MyE.new("a\nb").full_message
p MyE.new.full_message
p RuntimeError.new("").full_message
p RuntimeError.new("plain").full_message(highlight: false)

# a value of more than one kind
mixed = [MyE.new("boxed"), 5]
p mixed[0].full_message

# a class whose #message is its own
p Shout.new.full_message

# bad keywords
begin
  e.full_message(order: :middle)
rescue ArgumentError => x
  p x.message
end
begin
  e.full_message(highlight: 1)
rescue ArgumentError => x
  p x.message
end

# a raised exception starts with its raise point's frame
begin
  raise MyE, "raised"
rescue => r
  p r.full_message
  p r.full_message(highlight: true)
  p r.full_message(order: :bottom)
end
