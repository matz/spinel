# A class method `name` anywhere in the program put an exception's
# `e.class.name.to_s` on the handle path, where the class reader rendered a
# C name: the C did not compile.
class Named
  def self.name
    "custom"
  end
end

class AppError < StandardError; end

def label(e)
  e.class.name.to_s
end

def shown(e)
  e.class.to_s.to_s + " " + e.class.inspect.to_s
end

puts label(ArgumentError.new("a"))
puts label(AppError.new("b"))
puts shown(KeyError.new("c"))
anon = Class.new(StandardError)
puts label(anon.new("d")).empty?
puts Named.name
