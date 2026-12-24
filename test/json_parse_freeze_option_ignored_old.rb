require "json"
p JSON.parse('{"a":"s"}', freeze: true).frozen?
p JSON.parse('{"a":"s"}', freeze: true)["a"].frozen?
p JSON.parse('["s"]', freeze: true)[0].frozen?
p JSON.parse('{"a":"s"}').frozen?
