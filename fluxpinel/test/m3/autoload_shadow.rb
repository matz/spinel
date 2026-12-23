require "tmpdir"

Dir.mktmpdir do |dir|
  real = File.realpath(dir)
  d1 = File.join(real, "d1")
  d3 = File.join(real, "d3")
  Dir.mkdir(d1)
  Dir.mkdir(d3)
  File.write(File.join(d1, "shad_feat.rb"), "SHAD_LOADED = 1\n")
  File.write(File.join(d3, "shad_feat.rb"), "SHAD_LOADED = 3\n")

  $LOAD_PATH.unshift(d1)
  module M
  end
  M.autoload(:Y, "shad_feat")
  p [:before, M.autoload?(:Y)]
  p [:req1, require("shad_feat"), SHAD_LOADED]
  p [:after_req1, M.autoload?(:Y)]

  $LOAD_PATH.unshift(d3)
  p [:after_unshift, M.autoload?(:Y), require("shad_feat"), SHAD_LOADED]

  $LOAD_PATH.delete(d1)
  p [:after_delete_d1, M.autoload?(:Y)]

  module M2
  end
  M2.autoload(:Z, "manual_feat")
  $LOADED_FEATURES << File.join(d3, "manual_feat.rb")
  p [:manual_in_lp, M2.autoload?(:Z)]
end

# a source loaded under another name is no feature of a directory that has a file of its own
Dir.mktmpdir do |dir|
  real = File.realpath(dir)
  %w[other new old].each { Dir.mkdir(File.join(real, _1)) }
  File.write(File.join(real, "other", "target.rb"), "SYM_TARGET = (defined?(SYM_TARGET) ? SYM_TARGET : 0) + 1\n")
  File.write(File.join(real, "new", "sym_feat.rb"), "SYM_NEW = 1\n")
  File.symlink(File.join(real, "other", "target.rb"), File.join(real, "old", "sym_feat.rb"))

  require File.join(real, "other", "target.rb")
  $LOAD_PATH.unshift(File.join(real, "old"))
  $LOAD_PATH.unshift(File.join(real, "new"))
  module M3
  end
  M3.autoload(:SymNew, "sym_feat")
  p [:sym_autoload, M3.autoload?(:SymNew)]
  p [:sym_require, require("sym_feat"), defined?(SYM_NEW)]
  p [:sym_again, require("sym_feat")]
  p [:sym_after, M3.autoload?(:SymNew)]
end
