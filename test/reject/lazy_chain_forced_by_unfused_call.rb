# spinel: reject-unsupported: a lazy chain forced by `each_slice`
# A lazy chain written in place and forced by a call the pipeline does not
# fuse is held nowhere: refused naming that call, not as a chain held in a
# variable.
p (1..Float::INFINITY).lazy.map { _1 * 2 }.each_slice(2) { |a| break a if a[0] > 7 }
