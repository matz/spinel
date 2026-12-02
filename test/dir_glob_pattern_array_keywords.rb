# Dir.glob with an Array of patterns beside base:, flags: and sort:, a
# positional flags word, and the block form: each pattern is globbed in
# order under the same options and the results concatenated.
require "tmpdir"
dir = File.join(Dir.tmpdir, "sp_glob_pattern_array_#{Process.pid}")
Dir.mkdir(dir)
begin
  File.write(File.join(dir, ".hidden"), "h")
  File.write(File.join(dir, "visible"), "v")
  File.write(File.join(dir, "b.txt"), "b")
  Dir.mkdir(File.join(dir, "sub"))
  File.write(File.join(dir, "sub", "c.txt"), "c")

  p Dir.glob(["*", ".h*"], base: dir).sort
  p Dir.glob(["*", ".h*"], base: dir)
  p Dir.glob(["v*", "v*"], base: dir)
  p Dir.glob([], base: dir)
  p Dir.glob(["*.txt", "v*"], base: dir, sort: true)
  p Dir.glob(["*.txt", "v*"], base: dir, sort: false).sort
  p Dir.glob(["*", "*.txt"], base: dir, flags: File::FNM_DOTMATCH)
  p Dir.glob(["*", "**/*.txt"], File::FNM_DOTMATCH, base: dir)
  p Dir.glob(["v*"], 0, base: dir)
  pats = ["*.txt", "sub/*"]
  p Dir.glob(pats, base: dir)
  nested = [["v*", "sub"], "b*"]
  p Dir.glob(nested[0], base: dir)

  r = []
  Dir.glob(["*.txt", "v*"], base: dir) { |f| r << f }
  p r
  r = []
  p Dir.glob(["*.txt", "v*"], base: dir, sort: true) { |f| r << f.upcase }
  p r
  r = []
  Dir.glob(["*"], File::FNM_DOTMATCH, base: dir) { |f| r << f }
  p r

  Dir.chdir(dir) do
    p Dir.glob(["v*", "b*"], 0)
    p Dir.glob(["v*", "b*"], sort: false).sort
  end

  begin
    Dir.glob(["v*", 1], base: dir)
  rescue TypeError => e
    p e.class
  end
  begin
    Dir.glob(["v*"], base: dir, sort: 1)
  rescue ArgumentError => e
    p e.message
  end
ensure
  File.delete(File.join(dir, "sub", "c.txt"))
  Dir.rmdir(File.join(dir, "sub"))
  [".hidden", "visible", "b.txt"].each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
