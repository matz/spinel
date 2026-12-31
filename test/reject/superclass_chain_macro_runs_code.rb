# As test/superclass_chain_unplaced.rb, where the macro that the class in the middle calls runs code: a block argument, a
# default of a parameter, an ensure. It loads the file of the subclass in the middle of that class, so `stamp` is still
# the first class's there (CRuby prints :base for each).
require_relative "superclass_chain_macro_runs_code/loader"
begin
  Loader.file(ARGV.fetch(0, "no/such"))
rescue LoadError
  puts "none"
end
require_relative "superclass_chain_macro_runs_code/kit"
BlockMid
DefaultMid
KeywordMid
EnsureMid
p BlockToken.new.size, DefaultToken.new.size, KeywordToken.new.size, EnsureToken.new.size
