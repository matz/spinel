require_relative "extractkw"
p ExtractKw.split({}), ExtractKw.split({a: 1}), ExtractKw.split({1 => 2})
p ExtractKw.split({"a" => nil, a: false, 2 => :b, c: nil})
h = {x: "one", "y" => [2], z: 3}.freeze
p ExtractKw.split(h), h
