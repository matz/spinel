# set.rb, the first require of set in the process, with $LOADED_FEATURES
# frozen: false, as for set, which CRuby has before the program
$LOADED_FEATURES.freeze
rescued = ->(&b) { begin; b.call; rescue => e; e.class; end }
p [rescued.() { require "set.rb" }, rescued.() { require "set.rb" }, rescued.() { require "set" }]
p Set.new([1, 1]).size
