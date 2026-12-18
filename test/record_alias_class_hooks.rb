Row = Struct.new(:value)
def Row.method_missing(name, *args) = [:row, name, args]

class Other
  def self.method_missing(name, *args) = [:other, name, args]
end

def call_saved(klass)
  p klass.saved(3)
  p klass.public_send(:saved, 4)
end

call_saved(Row)
class << Row
  alias saved []
end
call_saved(Row)
call_saved(Other)

class Custom
  def self.method_missing(name, *args) = [:missing, name, args]
  def self.public_send(name, *args) = [:custom, name, args]
end
call_saved(Custom)
