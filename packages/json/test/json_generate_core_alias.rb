# JSON.generate(x) through another constant for JSON.
require "json"
J = JSON
module Tools
  Json = ::JSON
  def self.go(x) = Json.generate(x)
end
module App
  JSON = ::JSON
  def self.go(x) = JSON.generate(x)
end
puts J.generate([1]), Tools.go([2]), Tools::Json.generate([3]), App.go([4]), App::JSON.generate([5])
puts JSON.generate([6])
