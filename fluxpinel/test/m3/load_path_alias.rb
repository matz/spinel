# An alias that takes the name $LOAD_PATH leaves the list, which require uses
require "tmpdir"
kept = $LOAD_PATH
Dir.mktmpdir do |d|
  File.write("#{d}/lp_aliased.rb", "LP_ALIASED = 1")
  kept << d
  $lp_other = 1
  alias $LOAD_PATH $lp_other
  p $LOAD_PATH, kept.last == d
  kept = nil
  20_000.times { |i| [i.to_s] }
  p require("lp_aliased"), $:.last == d
end
