# Gem.path: the directories of GEM_PATH, then that of GEM_HOME.
require "rbconfig"

show = lambda do |home, path|
  env = { "GEM_HOME" => home, "GEM_PATH" => path, "RUBYOPT" => nil, "RUBYLIB" => nil }
  puts IO.popen([env, RbConfig.ruby, "-e", "p Gem.path"], &:read)
end
show.("/fxa", "/fxb")
show.("/fxa", "/fxb:/fxa:/fxc")
show.("/fxa", "/fxa")
