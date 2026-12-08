# A to_json's super that no method of the program answers is json's
# Object#to_json: the JSON string of the object's to_s.
require "json"

class Foo
  def to_s = "foo!"
  def to_json(*a) = "x" + super
end
p Foo.new.to_json

class Sub < Foo
  def to_s = "sub"
end
p Sub.new.to_json

# the arguments run and are dropped
class WithState
  def to_s = "ws"
  def to_json(st = nil) = "s" + super(st)
end
p WithState.new.to_json
p JSON.generate([WithState.new])

$ran = []
class Effect
  def to_s = "e"
  def to_json(*) = super(($ran << :arg; nil))
end
p Effect.new.to_json, $ran

# the default to_s
class Plain
  def to_json(*) = super
end
p Plain.new.to_json.start_with?("\"#<Plain:0x")

# a subclass that has its own, and one that inherits it
class Top
  def to_json(*) = "top"
end
class Mid < Top
  def to_json(*) = "mid:" + super
end
p Mid.new.to_json

# a splat and a bare super's rest: one argument at most, counted at run time
class Spread
  def to_s = "sp"
  def to_json(*a, &b) = super(*a, &b)
end
p Spread.new.to_json, Spread.new.to_json(nil)
begin
  Spread.new.to_json(nil, 1)
rescue ArgumentError => e
  puts e.message
end

class Bare
  def to_s = "bare"
  def to_json(*a) = super
end
p Bare.new.to_json, Bare.new.to_json(nil)
begin
  Bare.new.to_json(nil, 1)
rescue ArgumentError => e
  puts e.message
end
