# Under JSON.generate, a #to_json(*a) gets a State as its one argument, at
# the value's depth, and can pass it on to Hash#to_json and Array#to_json.
# Each generate makes its own State: a change to one is gone in the next.
require "json"

class Foo
  def to_json(*a)
    st = a[0]
    p [a.size, st.is_a?(JSON::State), st.depth, st.max_nesting]
    { "x" => [1, 2] }.to_json(*a)
  end
end

class Bar
  def to_json(*a) = [a.size, "b"].to_json(*a)
end

class Ind
  def to_json(*a)
    a[0].indent = "  " if $set
    { "y" => [1] }.to_json(*a)
  end
end

class Lim
  def to_json(*a)
    a[0].max_nesting = 1
    "1"
  end
end

class Exception
  def to_json(*a) = { "m" => message, "n" => a.size }.to_json(*a)
end

puts JSON.generate([Foo.new, Bar.new])
puts JSON.generate(Foo.new)
puts JSON.generate({ "k" => [Foo.new] })
puts JSON.generate({ "k" => Bar.new })
puts [Bar.new].to_json
puts JSON.dump([Foo.new])
puts JSON.generate([RuntimeError.new("boom")])
$set = true
puts JSON.generate([Ind.new])
$set = false
puts JSON.generate([Ind.new])
puts JSON.generate([Lim.new])
puts JSON.generate([[[1]], Bar.new])
