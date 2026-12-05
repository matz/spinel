# A literal Object.const_get of a builtin class name calls the program's
# own const_get where alias_method writes it
class << Object
  def mine(name, *rest) = [:mine, name]
  alias_method :const_get, :mine
end
p Object.const_get(:Time)
p Object.const_get(:StandardError)
