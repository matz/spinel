# spinel: gc-stress
# json's generator calls a program's #to_json with its State, one argument, so
# the keywords and the other positional parameters beside the State's take
# their defaults. A method with a keyword written by name was passed over, and
# the object written as its to_s. One that cannot take the call raises CRuby's
# ArgumentError.
require "json"

class Base
  def to_s = "to_s"
end
class Named < Base; def to_json(state = nil, only: nil) = "[\"named\",#{only.inspect.to_json}]"; end
class Required < Base; def to_json(state, only: %w[a b]) = only.to_json; end
class Rest < Base; def to_json(*state, only: "x") = [state.size, only].to_json; end
class RestTwo < Base; def to_json(s = nil, *r, only: 1) = [r.size, only].to_json; end
class Both < Base; def to_json(state = nil, only: nil, **rest) = [only, rest.size].to_json; end
class Two < Base; def to_json(state = nil, depth = 3) = depth.to_s; end
class Uses < Base
  def initialize(name) = @name = name
  def label = "label #{@name}"
  def to_json(state = nil, text: label, twice: text * 2) = [state.is_a?(JSON::State), text, twice, @name].to_json
end
class Kid < Named; end
class Many < Base; def to_json(a, b) = "1"; end
class Needs < Base; def to_json(state = nil, only:) = "1"; end

puts JSON.generate([Named.new, Kid.new, Required.new, Rest.new, RestTwo.new, Both.new, Two.new])
puts JSON.generate({ "u" => Uses.new("n") })
puts({ post: Named.new }.to_json, [Uses.new("m")].to_json)
puts JSON.pretty_generate([Named.new])
puts JSON.dump([Two.new, Rest.new])
puts Named.new.to_json(only: :id), Two.new.to_json(nil, 7)
[Many.new, Needs.new].each do |o|
  begin
    puts JSON.generate([o])
  rescue ArgumentError => e
    puts "#{e.class}: #{e.message}"
  end
end
