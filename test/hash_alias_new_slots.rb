module Tables
  Lookup = Hash
end
Lookup = Tables::Lookup

$cache = Tables::Lookup.new(3)
$cache[:z] = 2
p $cache[:x], $cache[:z]

WORDS = Lookup.new("missing")
WORDS["cat"] = "kitten"
p WORDS["dog"], WORDS["cat"]
$counts = Lookup.new(capacity: 3)
$counts[4] = 5
p $counts[2], $counts[4]

class Factory
  def self.new(*) = { value: 7 }
end
Other = Factory
$other = Other.new(2)
p $other[:value]

if ARGV.empty?
  module Guarded
    Hidden = Hash
    private_constant :Hidden
  end
end
begin
  $cache = Guarded::Hidden.new(p(3), capacity: p(4))
rescue NameError => error
  p error.class
end
p $cache[:z]

Maybe = Hash if ARGV.length > 10
begin
  $cache = Maybe.new(p(4))
rescue NameError => error
  p error.class
end
p $cache[:z]

module Outer
  module Internal
    Lookup = Hash
  end
  private_constant :Internal
end
begin
  $cache = Outer::Internal::Lookup.new(p(3))
rescue NameError => error
  p error.class
end
p $cache[:z]
