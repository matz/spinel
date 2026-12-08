# Integer#chr on a Bignum raises RangeError, with or without an encoding
def bv(plus = 0) = 0x8000_0000_0000_0000 + plus
begin; -1.chr; rescue RangeError => e; p e.message; end
begin; 256.chr; rescue RangeError => e; p e.message; end
begin; bv.chr; rescue RangeError => e; p e.message; end
begin; (-bv).chr; rescue RangeError => e; p e.message; end
begin; -1.chr(Encoding::UTF_8); rescue RangeError => e; p e.message; end
begin; bv.chr(Encoding::UTF_8); rescue RangeError => e; p e.message; end
begin; (-bv).chr(Encoding::BINARY); rescue RangeError => e; p e.message; end
