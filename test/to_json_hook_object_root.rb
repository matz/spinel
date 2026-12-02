# A #to_json defined on Object -- reopened there, or taken from a module
# included into Object -- answers for every value CRuby's json does not
# write itself: an instance of a plain class with no #to_json of its own,
# a Symbol, a Range, a Time. The hook's arms were keyed by the class's own
# chain, which does not name Object, so such a value was written by its
# #to_s instead.
require "json"
module Enc
  def to_json(options = nil) = raise(NotImplementedError, "pruned: #{self.class}#to_json")
end
class Object; include(Enc); end
class Pt
  def initialize(x) = @x = x
  attr_reader :x
end
class Own
  def to_json(*) = %("own")
end
class Priv
  private def to_json(*) = %("never")
  def to_s = "priv"
end
pt = Pt.new(5)
p pt.x
puts JSON.generate([1, "s", [2], { "a" => 1 }, 1.5, nil, true, 10**30])
puts JSON.generate([Own.new])
puts JSON.generate([Priv.new])
[pt, :sym, (1..2), Time.at(0).utc, Own.new, [pt]].each do |v|
  begin
    puts JSON.generate(v)
  rescue NotImplementedError => e
    puts "raised: #{e.message}"
  end
end
begin
  puts JSON.generate({ "k" => :sym })
rescue NotImplementedError => e
  puts "raised: #{e.message}"
end
