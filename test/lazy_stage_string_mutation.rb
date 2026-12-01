# A lazy stage's block that changes its String element in place changes the
# String the source holds, as in CRuby: the pipeline hands the block the
# String itself.
s = +"abc"
[s].lazy.map { |x| x << "!" }.first
p s
