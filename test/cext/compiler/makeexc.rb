require_relative "makeexc"
class Factory
  def exception(message) = ArgumentError.new(message)
end
class BadFactory
  def exception = 1
end

p MakeException.build
p MakeException.build("text")
p MakeException.build(ArgumentError)
p MakeException.build(ArgumentError, "given")
original = RuntimeError.new("original")
p MakeException.build(original).equal?(original)
p MakeException.build(original, "copy")
p MakeException.build(Factory.new, "custom")
p MakeException.build(ArgumentError, "given", ["one", "two"]).backtrace
[nil, 5, String, BadFactory.new].each do |bad|
  begin
    p MakeException.build(bad)
  rescue TypeError => e
    p e.message
  end
end
begin
  MakeException.build(1, 2, 3, 4)
rescue ArgumentError => e
  p e.message
end

class OwnError < StandardError
  def initialize(message = "default")
    super("<" + message + ">")
  end
end
p MakeException.build(OwnError)
p MakeException.build(OwnError, "custom")
class AsString
  def to_str = "converted"
end
begin
  p MakeException.build(AsString.new)
rescue TypeError => e
  p e.message
end

["", "\0tail", "a\0b"].each do |text|
  e = MakeException.build(text)
  p e.class, e.message, e.message.bytesize
end
class EmptyString
  def to_str = ""
end
p MakeException.build(EmptyString.new).message
begin
  raise MakeException.build("")
rescue => e
  p e.message
end

require "json"
[Exception, StandardError, OwnError, Errno::ECONNREFUSED, Errno::ENOENT, Errno::EPIPE, JSON::ParserError,
 IO::TimeoutError, Math::DomainError, Encoding::CompatibilityError, KeyError, StopIteration,
 FloatDomainError, ZeroDivisionError, SystemExit, Interrupt].each do |klass|
  e = MakeException.build(klass, "m")
  p e.class, e.message
  p MakeException.build(e).equal?(e)
  again = MakeException.build(e, "n")
  p again.class, again.message
end
p MakeException.build(Errno::ENOENT).message, MakeException.build(JSON::ParserError).message
begin
  raise MakeException.build(Errno::ECONNREFUSED, "m", ["here"])
rescue SystemCallError => e
  p e.errno == Errno::ECONNREFUSED::Errno, e.backtrace
end
[Object, Class, Comparable, Errno, Math, Struct.new(:a)].each do |bad|
  begin
    p MakeException.build(bad, "m")
  rescue TypeError => e
    p e.message
  end
end
