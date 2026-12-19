# require "json.rb" loads json and its #to_json, and a later require "json" is false.
p require("json.rb"), require("json")
p({ a: 1 }.to_json, [nil].to_json)
