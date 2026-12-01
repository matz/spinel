require 'date'

# `::Random.new(*args)` inside a module itself named Random reaches
# Object's Random, and the module's own `def self.new(*args)` never answers
# it: the splat is spread over Random.new's arity as it is at top level.
module Shadows
  module Random
    def self.new(*args) = ::Random.new(*args)
  end

  module Time
    def self.new(*args) = ::Time.new(*args)
  end

  module Date
    def self.new(*args) = ::Date.new(*args)
  end
end

p Shadows::Random.new(42).seed
p Shadows::Random.new(7).rand(1000) == ::Random.new(7).rand(1000)
p Shadows::Random.new.seed.is_a?(Integer)
p Shadows::Random.new(42).class

begin
  Shadows::Random.new(1, 2)
rescue ArgumentError => e
  p e.class
  p e.message
end

p Shadows::Time.new(2020, 1, 2, 3, 4, 5).year
p Shadows::Time.new(2020, 1, 2, 3, 4, 5).class

p Shadows::Date.new(2020, 1, 2).to_s
