# An alias of one of Exception's own methods, taken before the class defines
# the method itself, is Exception's: the def that calls it does not reach
# itself again.
class My < StandardError
  alias_method :old_message, :message
  alias old_inspect inspect
  alias_method :old_cause, :cause
  alias_method :old_backtrace, :backtrace
  alias_method :old_detailed, :detailed_message
  def message = "[m] " + old_message
  def inspect = "[i] " + old_inspect
  def cause = old_cause || :none
  def backtrace = old_backtrace || ["none"]
  def detailed_message(**opts) = "[d] " + old_detailed(**opts)
end
e = My.new("arg")
puts e.message, e.old_message
puts e.inspect, e.old_inspect
p e.cause, e.old_cause, e.backtrace, e.old_backtrace
puts e.detailed_message(highlight: false)
p e.detailed_message(highlight: true)

# a subclass and a value of more than one class
class Sub < My
  def message = "[sub] " + super
end
[Sub.new("s"), My.new("t"), RuntimeError.new("u")].each do |x|
  puts x.message
  puts x.detailed_message(highlight: false)
end

# through #to_s, which #message asks
class Text < StandardError
  alias_method :old_to_s, :to_s
  def to_s = "<" + old_to_s + ">"
end
puts Text.new("x").message, Text.new("x").old_to_s
begin
  raise Text, "raised"
rescue Text => t
  puts t.message
end

# an alias taken after the def is that def's
class After < StandardError
  def message = "def"
  alias_method :kept, :message
  def message = "later " + kept
end
puts After.new("x").message

# aliased alone, never redefined
class Only < Exception
  alias_method :text, :message
end
puts Only.new("only").text

# reflection names the method the alias took
m = My.new("a").method(:old_message)
p m.name, m.original_name, m.arity
d = My.instance_method(:old_detailed)
p d.name, d.original_name, d.arity, d.parameters
