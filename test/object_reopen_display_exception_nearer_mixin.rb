# A reopened Object#inspect and Exception#inspect, where StandardError
# gets its own inspect from an included module: CRuby finds the module's
# method first for an exception below StandardError.
module M
  def inspect = "M"
end
class Object
  def inspect = "LOUD"
end
class Exception
  def inspect = "EXC"
end
class StandardError
  include M
end
class E < RuntimeError; end
p E.new("m")
p Object.new
