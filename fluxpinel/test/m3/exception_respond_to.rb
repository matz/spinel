# respond_to? of an exception: the readers of its own class, not those of the
# other exception classes.
class Plain < StandardError; end

class WithResult < StandardError
  def result = 5
end

errors = [
  StandardError.new, TypeError.new("x"), Plain.new, WithResult.new, StopIteration.new, NameError.new("a"),
  NoMethodError.new("b"), KeyError.new("k"), FrozenError.new("x"), SystemExit.new, Errno::ENOENT.new,
  LoadError.new("x"), SignalException.new("INT"),
]
%i[result name key receiver errno status success? path signo args message backtrace full_message nope].each do |name|
  puts "#{name}: #{errors.select { |error| error.respond_to?(name) }.map(&:class).join(" ")}"
end

error = Plain.new
def error.key = 1
p error.respond_to?(:key), error.respond_to?(:result)

begin
  Integer("z")
rescue => e
  p e.respond_to?(:result), e.respond_to?(:message)
end

# the errors of an encoding conversion
FIELDS = %i[error_char destination_encoding source_encoding source_encoding_name destination_encoding_name error_bytes readagain_bytes incomplete_input?]
begin
  "\u00e9".encode("US-ASCII")
rescue => e
  p e.class, FIELDS.select { |m| e.respond_to?(m) }
end
p FIELDS.select { |m| Encoding::InvalidByteSequenceError.new("x").respond_to?(m) }
p FIELDS.select { |m| Encoding::CompatibilityError.new("x").respond_to?(m) }

# a builtin error of a library, whose methods come from the library
require "socket"
require "json"
p Socket::ResolutionError.new("x").respond_to?(:error_code), SocketError.new("x").respond_to?(:error_code)
begin
  JSON.parse("[1,")
rescue JSON::ParserError => e
  p e.respond_to?(:line), e.respond_to?(:column), e.respond_to?(:message)
end
class OwnResolution < Socket::ResolutionError; end
p OwnResolution.new("x").respond_to?(:error_code), Errno::ENOENT.new("x").respond_to?(:errno), Errno::ENOENT.new("x").respond_to?(:result)
