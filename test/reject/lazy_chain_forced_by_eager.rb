# spinel: reject-unsupported: a lazy chain forced by `eager`
# A chain written in place and forced by a call that neither the pipeline
# fuses nor the Lazy held as a value answers is refused at compile time, in
# the words of the first compile.
p [1, 2].lazy.map { |x| x }.eager.class
