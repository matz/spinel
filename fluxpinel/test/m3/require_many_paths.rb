require "tmpdir"

Dir.mktmpdir do |dir|
  root = File.realpath(dir)
  paths = Array.new(270) { |i| "#{root}/part#{i}.rb" }
  $runs = []
  paths.each_with_index do |path, i|
    File.write(path, "$runs << #{i}\nraise 'recursive' if require __FILE__\n")
    require path
  end
  GC.start
  p $runs.size, paths.count { |path| require path }
  $runs.clear
  [0, 127, 128, 269].each { |i| $LOADED_FEATURES.delete(paths[i]) }
  p paths.count { |path| require path }, $runs
  p paths.reverse.count { |path| require path }
end
