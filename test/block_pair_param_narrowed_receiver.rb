# A block with two parameters over a method parameter that one caller's
# argument types an Integer Array before an is_a? arm narrows it: the Hash
# that reaches it yields its pairs as a Hash does.
require "json"
st = JSON::State.new
p JSON.generate([5])
p [1, { "k" => nil }].to_json(st)
def pairs(h) = h.each { |k, v| p [k, v] }
def walk(o) = o.is_a?(Hash) ? pairs(o) : p(o)
walk([5])
walk({ "a" => 1 })
