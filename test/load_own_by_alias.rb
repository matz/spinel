# A `load` the program makes by alias is its own: no file is loaded for it.
def read_name(x) = [:own, File.basename(x)]
alias load read_name

p load("#{__dir__}/load_literal_file/lib/zz_load_b.rb")
p load("zz_load_nope.rb")
