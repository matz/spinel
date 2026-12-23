require "tmpdir"

# autoload? of a file under a symlinked $LOAD_PATH directory, and of an absolute path with "..": the feature that a
# require listed is the one that provides it
Dir.mktmpdir do |dir|
  t = File.realpath(dir)
  Dir.mkdir(File.join(t, "real"))
  Dir.mkdir(File.join(t, "other"))
  File.symlink(File.join(t, "real"), File.join(t, "link"))
  File.write(File.join(t, "real", "z.rb"), "module Zm; end\n")
  $LOAD_PATH.unshift(File.join(t, "other"))
  $LOAD_PATH.unshift(File.join(t, "link"))
  show = ->(name, path) { autoload(name, path); puts "#{name}: #{autoload?(name).to_s.sub(t, "T")}" }

  show.(:Bare, "z")
  show.(:Link, File.join(t, "link", "z.rb"))
  show.(:Real, File.join(t, "real", "z.rb"))
  show.(:DotDot, File.join(t, "real", "..", "real", "z.rb"))

  puts require("z")
  show.(:BareAfter, "z")
  show.(:LinkAfter, File.join(t, "link", "z.rb"))
  show.(:RealAfter, File.join(t, "real", "z.rb"))
  show.(:DotDotAfter, File.join(t, "real", "..", "real", "z.rb"))
  show.(:NoExtAfter, File.join(t, "real", "z"))
end
