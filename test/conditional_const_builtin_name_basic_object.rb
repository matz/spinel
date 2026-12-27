# A constant named as a builtin class whose write did not run: a class under BasicObject does not find the builtin.
module Flags; X = 1; end
class Blank < BasicObject
  IO = ::Flags if ::ARGV.size > 0
  def self.read = IO
end
class Plain
  IO = Flags if ARGV.size > 0
  def self.read = IO
end
begin
  Blank.read
  puts "found"
rescue NameError => e
  puts e.message
end
p Plain.read

# (in a body of Object's the lexical lookup reaches it)
class Object
  class Within < BasicObject
    IO = ::Flags if ::ARGV.size > 0
    def self.read = IO
  end
end
p Within.read
