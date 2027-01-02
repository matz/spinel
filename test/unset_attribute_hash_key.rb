# An attribute that initialize leaves unset is nil until it is written, and nil is a key like another
class Token
  attr_accessor :kind, :pos
  def initialize(pos) = @pos = pos
end
tokens = [Token.new(1), Token.new(2), Token.new(3)]
tokens[1].kind = "word"

p tokens.map(&:kind).tally
p tokens.map { |t| t.kind }.group_by { |k| k }

counts = Hash.new(0)
tokens.each { |t| counts[t.kind] += 1 }
p counts, counts[nil], counts["word"]

places = {}
tokens.each { |t| (places[t.kind] ||= []) << t.pos }
p places, places.keys

sums = Hash.new(0)
tokens.each { |t| sums[t.kind] += t.pos }
p sums.sort_by { |_, v| v }, sums.max_by { |_, v| v }

# one a superclass's initialize sets is not
class Base
  attr_reader :label
  def initialize = @label = "base"
end
class Derived < Base
end
p [Base.new, Derived.new].map(&:label).tally

# one a module brings
module Named
  attr_accessor :name_tag
end
class Person
  include Named
end
people = [Person.new, Person.new]
people[0].name_tag = "a"
p people.map(&:name_tag).tally

# the class's own
class Config
  class << self
    attr_accessor :mode
  end
end
modes = Hash.new(0)
modes[Config.mode] += 1
Config.mode = "fast"
modes[Config.mode] += 1
p modes
