# A constant's Array appended to at the top level of the file that defines it and of a file that one requires, beside a
# require whose files are not known as the program is compiled: which statements run code is asked of the constant's
# value, and that of the order of the files.
Dir["#{__dir__}/const_append_across_files/none/*.rb"].each { |f| require f }
require_relative "const_append_across_files/whole"

p LIST, SHIFTED, Part.new.size
LIST << NUM
p LIST.sum
p Words::ALL, Words.all
