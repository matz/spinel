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

# NoMethodError and the subclasses have it, and method objects call it
p NoMethodError.method_defined?(:original_message), OwnText.method_defined?(:original_message)
p KeyError.new("k").method(:original_message).call
p NoMethodError.new("n").original_message
begin
  ArgumentError.new("a").original_message
rescue NoMethodError => e
  puts e.message
end
