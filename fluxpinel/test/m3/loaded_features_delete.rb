# A path deleted from $LOADED_FEATURES is loaded again by the next require
# and by the next autoload of it, as a reloader (Zeitwerk) does
require "tmpdir"

Dir.mktmpdir do |dir|
  inc = File.join(dir, "inc.rb")
  File.write(inc, "$count = ($count || 0) + 1\n")
  inc = File.realpath(inc)
  r1 = require inc
  r2 = require inc
  $LOADED_FEATURES.delete(inc)
  r3 = require inc
  p [r1, r2, r3, $count, $LOADED_FEATURES.count(inc)]

  # a require of the file from inside it, while it runs, is false
  self_req = File.join(dir, "self_req.rb")
  File.write(self_req, "$inner = require(__FILE__)\n")
  self_req = File.realpath(self_req)
  p [require(self_req), $inner]
  $LOADED_FEATURES.delete(self_req)
  p [require(self_req), $inner]

  # a $LOAD_PATH name
  $LOAD_PATH.unshift(dir)
  p require("inc")
  $LOADED_FEATURES.delete(inc)
  p [require("inc"), $count]

  # unload and reload of an autoload
  foo = File.join(dir, "reload_foo.rb")
  File.write(foo, "module ReloadFoo; V = 1; end\n")
  foo = File.realpath(foo)
  Object.autoload(:ReloadFoo, foo)
  v1 = ReloadFoo::V
  Object.send(:remove_const, :ReloadFoo)
  deleted = $LOADED_FEATURES.delete(foo)
  File.write(foo, "module ReloadFoo; V = 2; end\n")
  Object.autoload(:ReloadFoo, foo)
  p [v1, deleted == foo, $LOADED_FEATURES.include?(foo), Object.autoload?(:ReloadFoo) == foo]
  p ReloadFoo::V
  p [Object.autoload?(:ReloadFoo), $LOADED_FEATURES.include?(foo)]

  # a bare autoload name, deleted and set again
  File.write(File.join(dir, "reload_bar.rb"), "module ReloadBar; V = :bar; end\n")
  Object.autoload(:ReloadBar, "reload_bar")
  p ReloadBar::V
  Object.send(:remove_const, :ReloadBar)
  $LOADED_FEATURES.delete(File.realpath(File.join(dir, "reload_bar.rb")))
  Object.autoload(:ReloadBar, "reload_bar")
  p [Object.autoload?(:ReloadBar), ReloadBar::V]

  # a frozen $LOADED_FEATURES: a file no require entered runs, and then the
  # require raises RuntimeError, at each require; load takes no feature
  $LOADED_FEATURES.freeze
  rescued = ->(&b) { begin; b.call; rescue => e; e.class; end }
  File.write(File.join(dir, "fresh.rb"), "$fresh = ($fresh || 0) + 1\n")
  fresh = File.realpath(File.join(dir, "fresh.rb"))
  p [rescued.() { require fresh }, $fresh, $LOADED_FEATURES.include?(fresh)]
  p [rescued.() { require "fresh" }, $fresh]
  File.write(File.join(dir, "loaded.rb"), "$loaded = ($loaded || 0) + 1\n")
  p [rescued.() { load File.join(dir, "loaded.rb") }, $loaded]
  # set, which CRuby has before the program, by either name: false
  p [rescued.() { require "set" }, rescued.() { require "set" }, rescued.() { require "set.rb" }, rescued.() { require "set.rb" }]
  File.write(File.join(dir, "auto_frozen.rb"), "$auto = ($auto || 0) + 1\n")
  Object.autoload(:AutoFrozen, File.join(dir, "auto_frozen.rb"))
  p [rescued.() { AutoFrozen }, $auto]
end

