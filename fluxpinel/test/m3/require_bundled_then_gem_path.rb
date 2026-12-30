# A library that comes with Fluxpinel provides its feature: a directory that
# $LOAD_PATH gets later, with a file of the same name, does not load it again
require "tmpdir"
p require("shellwords")
Dir.mktmpdir do |dir|
  File.write("#{dir}/shellwords.rb", "puts 'a second shellwords'\n")
  File.write("#{dir}/other_words.rb", "puts 'other words'\n")
  $LOAD_PATH.unshift(dir)
  autoload :SecondShell, "shellwords"
  p autoload?(:SecondShell)
  p require("shellwords"), require("shellwords.rb"), require("other_words"), require("other_words")
  $LOAD_PATH.shift
end
