# a block parameter an inner block reassigns to Integer#gcd (or lcm) of a boxed
# value is typed Bignum; the Integer element the outer each puts into it is
# lifted to one. The C assigned the Integer to the Bignum slot and did not build.
[0].each do |x|
  1.times { x = 6.gcd([].fetch(0, 4)) }
  p x
end
[0].each do |x|
  1.times { x = 6.lcm([].fetch(0, 4)) }
  p x
end
[2, 3].each do |y|
  1.times { y = y.gcd([].fetch(0, 4)) if y > 2 }
  p y
end
