# original_message, which did_you_mean gives NameError, KeyError,
# NoMatchingPatternKeyError and LoadError
[NameError, NoMethodError, KeyError, NoMatchingPatternKeyError, LoadError,
 ArgumentError, StopIteration, FrozenError].each do |k|
  begin
    raise k, "m"
  rescue Exception => e
    p [k, e.respond_to?(:original_message)]
  end
end

def message_of
  yield
rescue LoadError, StandardError => e
  e.respond_to?(:original_message) ? e.original_message : "no: #{e.message}"
end
p message_of { {a: 1}.fetch(:b) }
p message_of { raise LoadError, "q" }
p message_of { raise "r" }

class OwnText < NameError
  def to_s = "own"
end
p message_of { raise OwnText, "m" }

class Own < LoadError
  def original_message = "mine"
end
p message_of { raise Own, "m" }
p LoadError.method_defined?(:original_message), FrozenError.method_defined?(:original_message)

# the other classes do not have it, in a condition too
def t = puts(yield)
a = ArgumentError.new("a")
t { a.respond_to?(:original_message) ? a.original_message : "none" }
s = StopIteration.new("s")
puts(s.respond_to?(:original_message) ? "y" : "n")

class Msg < NameError
  def message = "msg"
end
begin
  Msg.new("x").original_message(1)
rescue ArgumentError => e
  p e.class
end
p NameError.new("a").exception("new").original_message

# a program's own exception class with the method answers too
class OwnMsg < StandardError
  def original_message = "own"
end
class OwnSub < OwnMsg
end
def own(e)
  raise e
rescue Exception => z
  [z.respond_to?(:original_message), z.respond_to?(:original_message) ? z.original_message : :no]
end
p own(OwnMsg.new("x")), own(OwnSub.new("x")), own(KeyError.new("k")), own(IndexError.new("k"))
