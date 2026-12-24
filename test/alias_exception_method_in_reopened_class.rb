# An alias of Exception's method in a reopened builtin exception is Exception's,
# as is a super there.
class StandardError
  alias_method :std_message, :message
  alias_method :std_detailed, :detailed_message
  def message = "[std] " + std_message
  def detailed_message(highlight: false, **) = "[std] " + std_detailed(highlight: highlight)
end
puts ArgumentError.new("arg").message, ArgumentError.new("arg").detailed_message(highlight: false)
puts StandardError.new("plain").std_message

# a super into it
class Over < ArgumentError
  def detailed_message(**opts) = "[over] " + super(**opts)
end
puts Over.new("arg").detailed_message(highlight: false)

# a reopened class with no alias
class ArgumentError
  def cause = super() || :none
end
p ArgumentError.new("arg").cause
