require "json"
class Object; def to_json(*a) = '"O!"'; end
class Foo; end
puts JSON.generate([Foo.new]).sub(/0x\h+/, "0xN")
puts JSON.generate([Object.new]).sub(/0x\h+/, "0xN")
puts JSON.generate([Rational(1,2)])
puts JSON.generate([1..2])
