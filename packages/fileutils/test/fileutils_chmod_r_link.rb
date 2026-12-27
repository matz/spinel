# chmod_R leaves a symbolic link in the tree alone: neither the file it names,
# which may be outside the tree, nor a link that names nothing is touched.
require "fileutils"
require "tmpdir"

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    FileUtils.mkdir_p("tree/sub")
    File.write("out", "")
    File.write("tree/f", "")
    File.chmod(0644, "out")
    File.symlink("../out", "tree/to_out")
    File.symlink("gone", "tree/dangling")
    FileUtils.chmod_R(0700, "tree")
    p File.stat("out").mode.to_s(8), File.stat("tree/f").mode.to_s(8), File.stat("tree/sub").mode.to_s(8)
  end
end
