# A Method held in a container calls through `fetch(*a, &__bam_b)` inside
# its wrapper: the block-carrying arm kept the splat whole, so `m.call(:b)`
# put the argument array where fetch's key reads, and the Hash answered
# NoMethodError on 'fetch' for its own call.
m = [Hash.instance_method(:fetch).bind({ a: 1 })][0]
p m.call(:a)
p m.call(:b) { 2 }
p m.call(:c, 3)

# the block rides the same held Method: a missing key runs it, a present
# key does not
flag = []
p m.call(:a) { flag << :ran; 4 }
p flag
p m.call(:x) { flag << :ran; 9 }
p flag

# &nil takes the no-block arm: a missing key with no default is KeyError
begin
  m.call(:d, &nil)
  p :no_error
rescue KeyError => e
  p e.class
end

# &proc rides the block arm
pr = proc { 8 }
p m.call(:e, &pr)

# the count the call gives still rules: fetch takes one or two
begin
  m.call
  p :no_error
rescue ArgumentError => e
  p e.class
end
