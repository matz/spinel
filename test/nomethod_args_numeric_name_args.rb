def t(tag, x)
  yield(x)
  p [tag, :noraise]
rescue NoMethodError => e
  p [tag, e.name, e.args, e.receiver.equal?(x)]
end
[Object.new, BasicObject.new].each do |o|
  n = 2
  t(1, o) { |x| x.round(2) }
  t(2, o) { |x| x.div(n) }
  t(3, o) { |x| x.pow(2) }
  t(4, o) { |x| x.gcd(2) }
  t(5, o) { |x| x.fdiv(2) }
  t(6, o) { |x| x.coerce(1) }
  t(7, o) { |x| x.clamp(1, 2) }
  t(8, o) { |x| x.digits(10) }
  t(9, o) { |x| x.ceil(1) }
  t(10, o) { |x| x.floor(1) }
  t(11, o) { |x| x.truncate(1) }
  t(12, o) { |x| x.divmod(2) }
  t(13, o) { |x| x.modulo(2) }
  t(14, o) { |x| x.remainder(2) }
  t(15, o) { |x| x.lcm(2) }
  t(16, o) { |x| x.upto(3) { } }
  t(17, o) { |x| x.downto(1) { } }
  t(18, o) { |x| x.step(3) { } }
  t(19, o) { |x| x.between?(1, 2) }
  t(20, o) { |x| x.allbits?(1) }
  t(21, o) { |x| x + 1 }
  t(22, o) { |x| x - n }
  t(23, o) { |x| x * 2 }
  t(24, o) { |x| x / 2 }
  t(25, o) { |x| x % 2 }
  t(26, o) { |x| x ** 2 }
  t(27, o) { |x| x < 1 }
  t(28, o) { |x| x <= 1 }
  t(29, o) { |x| x > 1 }
  t(30, o) { |x| x >= 1 }
  t(31, o) { |x| x <=> 1 }
  t(32, o) { |x| x & 1 }
  t(33, o) { |x| x | 1 }
  t(34, o) { |x| x ^ 1 }
  t(35, o) { |x| x << 1 }
  t(36, o) { |x| x >> 1 }
  t(37, o) { |x| x.bit_length }
  t(39, o) { |x| x.chr(n) }
  t(40, o) { |x| x.integer? }
  t(41, o) { |x| x.quo(2) }
  t(42, o) { |x| x.anybits?(1) }
  t(43, o) { |x| x.nobits?(1) }
  t(44, o) { |x| x.ceildiv(2) }
  t(45, o) { |x| x.pred }
end
