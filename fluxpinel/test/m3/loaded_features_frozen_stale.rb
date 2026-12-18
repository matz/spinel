require "tmpdir"

# a frozen $LOADED_FEATURES that lost a path a require entered raises
# FrozenError at each lookup, before a file runs
Dir.mktmpdir do |dir|
  File.write(File.join(dir, "stale.rb"), "$stale = ($stale || 0) + 1\n")
  stale = File.realpath(File.join(dir, "stale.rb"))
  File.write(File.join(dir, "other.rb"), "$other = ($other || 0) + 1\n")
  other = File.realpath(File.join(dir, "other.rb"))
  require stale
  $LOADED_FEATURES.delete(stale)
  $LOADED_FEATURES.freeze
  Object.autoload(:StaleAuto, stale)
  rescued = ->(&b) { begin; b.call; rescue => e; e.class; end }
  p [rescued.() { require stale }, rescued.() { require other }, $stale, $other]
  p [rescued.() { Object.autoload?(:StaleAuto) }, rescued.() { StaleAuto }, $stale]
end
