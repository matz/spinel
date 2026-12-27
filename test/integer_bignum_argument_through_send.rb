# remainder, ceildiv and gcdlcm of an Integer with a Bignum argument, called
# through send or a Method object.
big = 2**65
p 12.send(:remainder, 2**65), -7.send(:remainder, 2**65), -7.send(:remainder, -(2**65))
p 12.send(:ceildiv, 2**65), 12.send(:ceildiv, -(2**65)), -7.send(:ceildiv, 2**65)
p 12.public_send(:remainder, big), 12.public_send(:ceildiv, big)
pair = 12.send(:gcdlcm, 2**65)
p pair, pair.class, pair[1] == 3 * 2**65
p 12.send(:gcdlcm, 18), 12.send(:remainder, 5), 12.send(:ceildiv, 5)
p 12.method(:remainder).call(2**65)
p 12.method(:ceildiv).call(2**65)
p 12.method(:gcdlcm).call(2**65)
p [18, big].map { |b| 12.send(:gcdlcm, b) }
p (2**70).send(:gcdlcm, big), (2**70).send(:remainder, big), (2**70).send(:ceildiv, big)
