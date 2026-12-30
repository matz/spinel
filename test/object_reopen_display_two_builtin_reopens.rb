# A reopened Object#inspect beside reopened Exception#inspect and
# StandardError#inspect: an exception below StandardError takes
# StandardError's, the nearer one.
class Object
  def inspect = "LOUD"
end
class Exception
  def inspect = "EXC"
end
class StandardError
  def inspect = "SE"
end
class E < RuntimeError; end
class F < ArgumentError; end
p ArgumentError.new("m")
p E.new("m")
p F.new("m")
p Object.new
