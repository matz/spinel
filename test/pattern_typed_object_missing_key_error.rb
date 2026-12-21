# A typed object a hash pattern deconstructs, missing a key the pattern
# names: NoMatchingPatternKeyError with that key, read off the answer its
# #deconstruct_keys gave the match (it is not called again)
class Shape
  def initialize(v) = @v = v
  def deconstruct_keys(k)
    $calls += 1
    {x: @v}
  end
end
$calls = 0
def try
  yield
rescue NoMatchingPatternError => e
  p [e.class, e.message.sub(/0x\h+/, "X")]
  p e.key if e.respond_to?(:key)
end
w = Shape.new(1)
try { w => {y:}; p y }
try { w => {x: String}; p :bad }
try { w => {x: 1, z: Integer}; p :bad }
p $calls
