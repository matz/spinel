# RubyGems finds a plugin by a glob under each directory of the load path
# (Gem.find_files), and a plugin loader requires each file it answers. A
# compiled program finds those of its own files (it requires the plugins too),
# the loader's require names only them, and the files required after it keep
# their order, so an alias across two of them reads the def it captures.
$LOAD_PATH.unshift File.join(__dir__, "gem_find_files_plugins")
module Plugins
  LOADED = []
  def self.load_plugins
    return unless defined? Gem
    Gem.find_files("gfp/*_plugin.rb").each { |path| require path }
  end
end
Plugins.load_plugins
p Plugins::LOADED.sort
p Gem.find_files("gfp/*_plugin.rb").map { |f| File.basename(f) }.sort
p Gem.find_files("gfp/nothing_*.rb")
require "app"
require "multi"
require "jobs"
puts App.boot
require "gfp/alpha_plugin"
require "gfp/beta_plugin"
