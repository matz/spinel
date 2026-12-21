# The block parameter of times on a count that grew into a Bignum slot
# is an Integer: its `<<` is a shift, not an Array's push.
k = 1
k *= 2 while k < 4
k.times { |i| p(i << 1) }
k.times { |i| print(i << 2, " ") }
puts
begin
  k.times { |i| p(i << nil) }
rescue TypeError => e
  puts e.class
end
