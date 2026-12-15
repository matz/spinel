# A class method that shares its name with an annotated instance method is
# not the call the annotation is judged against: the program runs.
class Other
  def write(s) = 1
end

class K
  #: (IO) -> void
  def put(io) = io.write("x")

  def self.go = 1
end

begin
  K.put(Other.new)
rescue NoMethodError => e
  puts e.class
end
p K.go
