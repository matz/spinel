# JSON.generate(x) runs what the program put in place of the package's, and a
# name of JSON's other than JSON calls the package's.
require "json"
J = JSON
module Loud
  def generate(obj, opts = nil) = "loud " + super
end
JSON.singleton_class.prepend(Loud)
puts JSON.generate([1])
puts J.generate([2])
