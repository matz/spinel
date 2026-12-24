# A package's native function takes an object with #to_str for a String
# argument, and an Array splatted over its arguments.
require "base64"
require "json"
class Name
  def initialize(s) = @s = s
  def to_str = @s
end
class Wrong
  def to_str = 5
end
def try
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
try { Base64.encode64(Name.new("abc")) }
try { Base64.strict_encode64(Name.new("abc")) }
try { Base64.strict_encode64(Wrong.new) }
try { JSON.parse(Name.new("[1]")) }
args = ["xyz"]
try { Base64.encode64(*args) }
try { Base64.encode64(*["x"]) }
try { Base64.strict_encode64(*[Name.new("n")]) }
try { Base64.strict_encode64(*[nil]) }
try { Base64.strict_encode64(*[]) }
try { Base64.strict_encode64(*%w[a b]) }
try { JSON.parse(*["[1, 2]"]) }
[Name.new("q"), "q"].each { |x| try { Base64.strict_encode64(x) } }
