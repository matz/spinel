# A lazy stage after each_slice over an endless Range: the pipeline groups
# the stream only right ahead of the terminal, refused naming the line.
# spinel: reject-unsupported: a lazy stage after each_slice or each_cons
p (1..).lazy.each_slice(2).map { |x| x.sum }.first(2)
