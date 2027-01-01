# A `load` the program defines by name in Object is its own: no file is
# loaded for it.
Object.send(:define_method, "load") { |x| [:own, File.basename(x)] }

p load("#{__dir__}/load_literal_file/lib/zz_load_b.rb")
p load("zz_load_nope.rb")
