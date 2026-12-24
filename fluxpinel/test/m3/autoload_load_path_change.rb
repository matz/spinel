# An autoload asks $LOAD_PATH as it is at the read: an entry replaced, a
# directory made after the first search, a relative entry after a chdir.
require "tmpdir"
require "fileutils"

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  put = lambda do |path, name|
    FileUtils.mkdir_p(File.dirname("#{dir}/#{path}"))
    File.write("#{dir}/#{path}", "#{name} = #{path.dump}\n")
  end
  put.("a/fxal_one.rb", "FxalOne")
  put.("b/fxal_two.rb", "FxalTwo")
  put.("w1/lib/fxal_four.rb", "FxalFour")
  $LOAD_PATH.unshift("#{dir}/a", "#{dir}/later", "lib")

  autoload :FxalOne, "fxal_one"
  autoload :FxalTwo, "fxal_two"
  autoload :FxalThree, "fxal_three"
  autoload :FxalFour, "fxal_four"
  p autoload?(:FxalOne), FxalOne, autoload?(:FxalOne), require("fxal_one")

  $LOAD_PATH[0] = "#{dir}/b"
  p autoload?(:FxalTwo), require("fxal_two"), autoload?(:FxalTwo), FxalTwo

  put.("later/fxal_three.rb", "FxalThree")
  p require("fxal_three"), autoload?(:FxalThree), FxalThree

  Dir.chdir("#{dir}/w1") { p FxalFour, autoload?(:FxalFour), require("fxal_four") }
end
