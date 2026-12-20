def top_event = 1
class Object
  def event = 2
end
class Child
  public :top_event unless ARGV.empty?
  private :event unless ARGV.empty?
end
def query(n)
  p Child.public_method_defined?(n, true)
  p Child.private_method_defined?(n, true)
end
query(:event)
query(:top_event)
class Object
  private :event
  public :top_event
end
query(:event)
query(:top_event)

Record = Struct.new(:value)
class Row < Record
  private :value unless ARGV.empty?
end
n = :value
p Row.public_method_defined?(n, true)
class Record
  protected :value
end
p Row.protected_method_defined?(n, true)
p Row.private_method_defined?(n, false)
p Record.protected_method_defined?(n, false)
