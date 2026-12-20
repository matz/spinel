# Plain String, Array and Hash values are serialized natively by JSON::State
# and JSON::Coder after Hash#to_json, Array#to_json or String#to_json is
# overridden (as ActiveSupport does), while subclasses dispatch #to_json.
require "json"

class Hash
  def to_json(options = nil)
    raise "unexpected Hash#to_json(#{options.class})" if options && !options.is_a?(Hash) && instance_of?(Hash)
    "\"hash_override:#{size}\""
  end
end

class Array
  def to_json(options = nil)
    raise "unexpected Array#to_json(#{options.class})" if options && !options.is_a?(Hash) && instance_of?(Array)
    "\"array_override:#{size}\""
  end
end

class String
  def to_json(options = nil)
    raise "unexpected String#to_json(#{options.class})" if options && !options.is_a?(Hash) && instance_of?(String)
    "\"string_override:#{self}\""
  end
end

class SubH < Hash; end
class SubA < Array; end
class SubS < String; end

st = JSON::State.new
coder = JSON::Coder.new

p JSON.generate({ "a" => [1, "x", { "b" => 2 }] })
p st.generate({ "a" => [1, "x", { "b" => 2 }] })
p coder.dump({ "a" => [1, "x", { "b" => 2 }] })
p JSON.generate([1, "y", { "c" => 3 }])
p st.generate([1, "y", { "c" => 3 }])
p coder.dump([1, "y", { "c" => 3 }])
p JSON.generate("hello")
p st.generate("hello")
p coder.dump("hello")

sh = SubH.new
sh["k"] = 1
sa = SubA.new([1, 2])
ss = SubS.new("hi")
p JSON.generate(sh), st.generate(sh)
p JSON.generate(sa), st.generate(sa)
p JSON.generate(ss), st.generate(ss)
