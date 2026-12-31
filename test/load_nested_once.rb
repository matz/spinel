# A load in a file that runs once, and the load path that a loaded file starts
# with: the one at the call, which a library read in between does not change.
require "json"
$:.unshift "#{__dir__}/load_nested_once/lib"
load "#{__dir__}/load_nested_once/zz_child.rb"
puts JSON.generate([1])
