# A program that requires csv and uses none of it carries what the file builds
# when it loads (the Hashes of converters, a Struct), and none of its classes'
# own methods.
# absent: sp_RowScanner_initialize sp_OptionScanner_initialize sp_Table_initialize sp_CSV_initialize
require "csv"
puts "x"
