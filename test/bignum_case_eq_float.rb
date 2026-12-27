# A Bignum === a Float, and a Float === a Bignum, compare as == does,
# exactly; so does a computed send of any Bignum method with a Float.
x = 2**70
f = [1.0, 2.0**70][ARGV.size]
p x === f
p f === x
p x === (2.0**70)
p (2.0**70) === x
p x == f
[Float::INFINITY, Float::NAN].each do |n|
  begin
    p (2**70).__send__([:round, :itself][ARGV.size], n)
  rescue => e
    p e.class
  end
end
