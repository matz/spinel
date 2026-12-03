# The json hook's answers and arms, as CRuby's generator has them: a boxed
# answer that is an Array or a Hash names its class in the TypeError (not
# "Object"); a String-typed answer that is nil at run time is the TypeError
# too (not the object's #to_s); a reopened Symbol's or Range's private
# #to_json, and a blank-slate class (an explicit BasicObject descent), stand
# ahead of Object's #to_json: the walk writes the value as it does with none.
require "json"
class Object
  def to_json(*) = %("root")
end
class Ary
  def initialize(k) = @k = k
  def to_json(*) = @k == 1 ? %("1") : (@k == 2 ? [] : {})
end
class Nilly
  def initialize(ok) = @ok = ok
  def to_json(*) = @ok ? %("x") : nil
end
class Blank < BasicObject
  def to_s = "blank"
end
class Symbol
  private def to_json(*) = %("symown")
end
class Range
  private def to_json(*) = %("rangeown")
end
[Ary.new(2), Ary.new(3), Nilly.new(false)].each do |v|
  begin
    puts JSON.generate(v)
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end
puts JSON.generate([Ary.new(1), Nilly.new(true)])
puts JSON.generate([:sym, 1..2, Object.new])
puts JSON.generate(Blank.new)
puts JSON.generate([Blank.new])
