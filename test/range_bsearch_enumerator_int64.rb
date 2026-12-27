# spinel: int64
# A blockless bsearch of a Range past 2^31 probes as its block form does.
p (0..2**40).bsearch.first(2)
p (0..2**40).bsearch.each { |x| x >= 2**35 }
p (2**33..).bsearch.each { |x| x >= 2**34 }
