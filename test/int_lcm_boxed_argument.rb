# Integer#lcm and #gcd by an argument only the run time knows: an Integer of
# either size, or a TypeError.
def arg(i) = [2**65, 18, "s", 2.5, nil][i]

p 12.send(:lcm, arg(0)), 12.send(:gcd, arg(0)), 12.public_send(:lcm, arg(1))
p 12.method(:lcm).call(arg(0)), 12.method(:gcd).call(arg(1))
big = arg(0)
p [12, 3].map { |n| n.lcm(big) }, [12, 3].map { |n| n.gcd(big) }
p 12.lcm(arg(1)) + 1, 12.gcdlcm(arg(0))

[2, 3, 4].each do |i|
  begin
    12.send(:lcm, arg(i))
  rescue TypeError => e
    puts e.message
  end
  begin
    12.gcd(arg(i))
  rescue TypeError => e
    puts e.message
  end
  begin
    [12, "s"][0].gcdlcm(arg(i))
  rescue TypeError => e
    puts e.message
  end
end
