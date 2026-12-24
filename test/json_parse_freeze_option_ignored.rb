require "json"
r = JSON.parse('{"a":[1]}', freeze: true)
p [r.frozen?, r["a"].frozen?]
