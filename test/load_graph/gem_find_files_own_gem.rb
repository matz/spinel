# A program's own Gem.find_files may answer any file: a plugin loader's
# require of what it answers then names any file of the program, not only
# those the glob names.
$LOAD_PATH.unshift File.join(__dir__, "gem_find_files_own_gem")
module Gem
  def self.find_files(glob, check_load_path = true) = ["other"]
end
module Plugins
  def self.load_plugins
    Gem.find_files("gfp/*_plugin.rb").each { |path| require path }
  end
end
Plugins.load_plugins
p OTHER_LOADED
require "other"
