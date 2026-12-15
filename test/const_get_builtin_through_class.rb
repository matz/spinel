# A const_get on a class or module reaches Object's constants last, the
# builtin classes and modules among them, also where the name is a
# parameter's value.

module Finder
  def find(k) = const_get(k)
end

class Model
  extend Finder
  def self.own(k) = const_get(k)
end

class Other
  LOCAL = 1
  extend Finder
end

p Model.find(:String)
p Model.find("Comparable")
p Model.find(:Integer)
p Other.find(:LOCAL)
p Other.find(:Array)
p Model.own(:Hash)
p Model.const_get(:Float)

n = ARGV.size > 5 ? "Nope" : "Struct"
p Model.const_get(n)

begin
  Model.find(:Missing)
rescue NameError => e
  puts e.message
end

begin
  Model.const_get(:String, false)
rescue NameError => e
  puts e.message
end
