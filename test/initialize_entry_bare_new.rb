# Square's file is loaded under a condition, so the load order leaves to
# run time whether Square's initialize or Shape's runs for it: its
# constructions take the initialize entry of their count. The bare `new`
# in Square.make passes a String and an Integer; the entry's parameters
# take the types of that call too, as `Square.new(7, 8)` gives its own.
require_relative "initialize_entry_bare_new/shapes" if ARGV.size < 5
p Square.make(5).size, Square.make(6).name
p Square.new(7, 8).name
