require_relative "toenc"
class BadName
  def to_str = 2
end
class Name
  def to_str = "utf-8"
end
class HiddenName
  private def to_str = "utf-8"
end
class NoName
  def to_str = nil
end
class OneArgument
  def respond_to?(name) = name == :to_str
  def to_str = "utf-8"
end
class Denied
  def respond_to?(name) = false
  def to_str = "utf-8"
end
class Bare < BasicObject
  def to_str = "utf-8"
end
class Relayed < BasicObject
  def respond_to?(*args) = one(*args)
  def one(name) = true
  def to_str = "utf-8"
end
class NoMethodObject
  def method(name) = raise(NotImplementedError, "method")
  def to_str = "utf-8"
end
class Empty < BasicObject
end
class ThreeArguments
  def respond_to?(name, all, more) = true
  def to_str = "utf-8"
end
class Answers
  def respond_to?(name) = name == :to_str
  def method_missing(name, *args) = name == :to_str ? "utf-8" : super
end
class Promises
  def respond_to_missing?(name, all) = true
end
SINGLE = Empty.new
def SINGLE.to_str = "utf-8"
["utf-8", "BINARY", "US-ASCII", Encoding::UTF_8, Encoding::BINARY, Name.new, BadName.new, HiddenName.new, NoName.new,
 OneArgument.new, Denied.new, Bare.new, Relayed.new, NoMethodObject.new, Answers.new, Promises.new, Empty.new, SINGLE, ThreeArguments.new, "no-such", 5, nil, "utf-8\0x"].each do |v|
  begin
    p ToEnc.convert(v).name
  rescue StandardError => e
    p [e.class, e.message]
  end
  begin
    p ToEnc.indexed(v)&.name
  rescue StandardError => e
    p [e.class, e.message]
  end
end
