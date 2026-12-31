require "tmpdir"

Dir.mktmpdir do |dir|
  root = File.realpath(dir)
  link = "#{root}/feature.rb"
  target = "#{root}/target.rb"
  $runs = []
  File.write(target, "$runs << :target")
  File.symlink(target, link)
  p require(link), require(target)
  $LOADED_FEATURES.delete(link)
  File.delete(link)
  File.write(link, "$runs << :file")
  GC.start
  p require(link), require(target), require(link)
  p $runs
end
