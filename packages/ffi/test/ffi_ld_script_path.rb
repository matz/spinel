# spinel: not-cruby -- exercises the package's loader path comparison
require "ffi"
require "tmpdir"

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    Dir.mkdir("alias")
    Dir.mkdir("real")
    Dir.mkdir("real/sub")
    File.write("alias/sample", "")
    File.write("real/sample", "")
    File.symlink("../real/sub", "alias/link")
    tried = "alias/link/../sample"
    p FFI.__ld_script_path?("real/sample", tried)
    p FFI.__ld_script_path?("alias/sample", tried)
    p FFI.__ld_script_path?("real/sample", "missing/sample")
    p FFI.__ld_script_path?("missing/sample", tried)
    p FFI.__ld_script_path?("real/sample", "sample")
  end
end
