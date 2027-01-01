# A word-sized receiver still has sign bits beyond one machine word.
mask = 1 << 100
p [(-1).allbits?(mask), (-1).anybits?(mask), (-1).nobits?(mask)]
p [7.allbits?(mask), 7.anybits?(mask), 7.nobits?(mask)]
p [(-2).allbits?(mask + 1), (-2).anybits?(mask + 1), (-2).nobits?(mask + 1)]
p [(-1)[-mask], (-1)[mask], 7[mask], 7[-mask]]
small = mask - mask + 1
p [7[small], (-7)[small], 7.allbits?(small)]
