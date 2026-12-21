# A boxed object a hash pattern deconstructs, missing a key the pattern
# names: NoMatchingPatternKeyError with that key, read off the answer its
# #deconstruct_keys gave the match (it is not called again)
class Shape
  def deconstruct_keys(k)
    $calls += 1
    {x: 1}
  end
end
$calls = 0
at_exit { p $calls }
def try
  yield
rescue NoMatchingPatternError => e
  p [e.class, e.message.sub(/0x\h+/, "X")]
  p e.key if e.respond_to?(:key)
end
w = [Shape.new, 1, "s"].first
try { w => {y:}; p y }
try { w => {x: String}; p 1 }
try { case w; in {y:} then p y; end }
