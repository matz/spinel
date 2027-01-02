# A definer of the program's own is called with no block too, and raises nothing: in its class and in a class below it,
# while one of another class still raises
class Own
  define_singleton_method(:define_singleton_method) { |n| n }
  p define_singleton_method(:x)
end
class Other
  begin
    define_singleton_method(:x)
  rescue ArgumentError => e
    puts "Other: #{e.message}"
  end
end
class Named
  def self.define_method(n) = puts("own #{n}")
  define_method(:x)
end
class Below < Named
  define_method(:y)
end
class Beside
  begin
    define_method(:x)
  rescue ArgumentError => e
    puts "Beside: #{e.message}"
  end
end
# ...also where a class written by another name is the one that has it
class Answers
  def self.define_singleton_method(n) = "own #{n}"
end
::Alias = Answers
class Alias
  p define_singleton_method(:x)
end
Object.const_set(:Named2, Answers)
class Named2
  p define_singleton_method(:y)
end
# the call as an argument
class ArgOwnDefiner
  def self.define_singleton_method(n) = "own #{n}"
  p define_singleton_method(:z)
end
class ArgNoDefiner
  begin
    p define_singleton_method(:x)
  rescue ArgumentError => e
    puts e.message
  end
end
class ArgOwnDefinerSub < ArgOwnDefiner
  p define_singleton_method(:w)
end
