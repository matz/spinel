# A feature path that a link names again for another file no longer holds
# the file it named before; a Location of a file required through a link
# gives the link in path and the real file in absolute_path.
require "tmpdir"

Dir.mktmpdir do |dir|
  d = File.realpath(dir)
  a = "#{d}/a.rb"
  b = "#{d}/b.rb"
  l = "#{d}/l.rb"
  File.write(a, "$runs << :a\n")
  File.write(b, "$runs << :b\n")
  $runs = []
  File.symlink(a, l)
  p require(l), require(a)
  $LOADED_FEATURES.delete(l)
  File.delete(l)
  File.symlink(b, l)
  p require(l), require(b), require(l)
  p require(a), require(a)
  p $runs

  c = "#{d}/c.rb"
  e = "#{d}/e.rb"
  m = "#{d}/m.rb"
  File.write(c, "$runs << :c\n")
  File.write(e, "$runs << :e\n")
  $runs = []
  File.symlink(c, m)
  p require(m)
  File.delete(m)
  File.symlink(e, m)
  p require(m), require(e)
  $LOADED_FEATURES.delete(m)
  p require(m)
  p $runs, $LOADED_FEATURES.grep(/#{Regexp.escape(d)}\/[cem]\.rb/).map { File.basename(_1) }

  File.write("#{d}/f.rb", "$runs << :f\n")
  File.write("#{d}/g.rb", "$runs << :g\n")
  n = "#{d}/n.rb"
  $runs = []
  $LOAD_PATH.unshift d
  File.symlink("#{d}/f.rb", n)
  p require("n")
  File.delete(n)
  File.symlink("#{d}/g.rb", n)
  p require("n"), require("g"), require(n)
  $LOADED_FEATURES.delete(n)
  p require("n")
  $LOAD_PATH.shift
  p $runs, $LOADED_FEATURES.grep(/#{Regexp.escape(d)}\/[fgn]\.rb/).map { File.basename(_1) }

  File.write("#{d}/h.rb", "$runs << :h\n")
  File.write("#{d}/i.rb", "$runs << :i\n")
  q = "#{d}/q.rb"
  $runs = []
  File.symlink("#{d}/h.rb", q)
  Dir.chdir(d) do
    p require("./q.rb")
    File.delete(q)
    File.symlink("#{d}/i.rb", q)
    p require("./q"), require("./i"), require(q)
    $LOADED_FEATURES.delete(q)
    p require("./q")
  end
  p $runs, $LOADED_FEATURES.grep(/#{Regexp.escape(d)}\/[hiq]\.rb/).map { File.basename(_1) }

  r = "#{d}/real.rb"
  k = "#{d}/link.rb"
  File.write(r, "$loc = caller_locations(0, 1).first\ndef where = caller_locations(0, 1).first\n")
  File.symlink(r, k)
  require k
  p [$loc.path == k, $loc.absolute_path == r]
  w = where
  p [w.path == k, w.absolute_path == r]
  p caller_locations(0, 1).first.absolute_path == File.expand_path(__FILE__)
end
