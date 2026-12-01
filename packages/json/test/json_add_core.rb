# json/add/core (plus rational, complex, set): each core class written as
# {"json_class": ...} by generate, pretty_generate and to_json, and read back
# by create_additions (json.rb's Loader; the add files in json/add/).
require "json/add/core"
require "json/add/rational"
require "json/add/complex"
require "json/add/set"

Pt = Struct.new(:x, :y)
doc = [1..3, 1...2, :sym, /ab+c/i, Time.at(1700000000, 5, :usec).utc, Pt.new(1, 2),
       RuntimeError.new("boom"), Rational(3, 4), Complex(1, 2), Set[1, 2], Date.new(2024, 2, 29)]
s = JSON.generate(doc)
puts s
puts JSON.pretty_generate(doc[0, 4])
puts doc.map(&:to_json).join(" ")
back = JSON.parse(s, create_additions: true)
# (a Time read back is in the local zone: shown in UTC, so the test does not
# depend on where it runs)
back.each { |v| puts "#{v.class}: #{(v.is_a?(Time) ? v.utc : v).inspect}" unless v.is_a?(Exception) }
e = back[6]
puts "#{e.class}: #{e.message}"
p JSON.parse(s).first
