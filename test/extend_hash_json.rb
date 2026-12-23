# json's own case (#16373): a Hash whose module answers every name, given to JSON.
require "json"
module MethodMissing
  def method_missing(name, *args); end
  def respond_to_missing?(name, include_private)
    true
  end
end
class T
  def setup
    @hash = { 'a' => 2, 'b' => 3.141, 'c' => 'c', 'd' => [1, "b", 3.14], 'e' => { 'foo' => 'bar' }, 'g' => "\"\0\037" }
    @hash_mm = { 'a' => 2, 'b' => 3.141, 'c' => 'c', 'd' => [1, "b", 3.14], 'e' => { 'foo' => 'bar' }, 'g' => "\"\0\037" }
    @hash_mm.extend MethodMissing
  end
  def run
    p JSON[@hash_mm] == JSON[@hash], JSON(@hash_mm), JSON.generate(@hash_mm)
    p JSON.generate(@hash_mm, indent: "  ")
    p @hash_mm.to_str, @hash.respond_to?(:to_str), @hash_mm.respond_to?(:to_str)
  end
end
t = T.new
t.setup
t.run
