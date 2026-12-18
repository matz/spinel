# json's #to_json of a core value leaves a block unused, and a Method
# captured from it answers the same with a block or without.
require "json"
p(12.to_json { })
p([1, "a"].to_json { |x| x })
p({ "k" => 2 }.to_json(&nil))
m = Integer.instance_method(:to_json)
p m.class
b = m.bind(12)
p b.call
p(b.call { })
