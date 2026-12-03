# spinel: gc-stress
# Dir.glob's order and repeats are CRuby's: a directory's names sorted and
# each answer before those beneath it (depth first), a pattern that starts
# with a brace globbed one alternative at a time with a repeat kept, and a
# brace later in a pattern expanded where the walk reaches it.
require "tmpdir"
dir = File.join(Dir.tmpdir, "sp_glob_walk_order_#{Process.pid}")
dirs = %w[a a/b a-b c c/b c/b/e .h xa xb xb/a]
files = %w[a/x a/b/z.txt a-b/y.txt b b.txt c/b/d c/b/e/b .h/q.txt xa/a xa/b xb/b xb/a/k]
Dir.mkdir(dir)
begin
  dirs.each { |d| Dir.mkdir(File.join(dir, d)) }
  files.each { |f| File.write(File.join(dir, f), f) }
  Dir.chdir(dir) do
    ["**/*", "**/b", "**/*.txt", "*/*", "**/", "*/", "**/*/", "**/b/*", "a/**/**/*.txt",
     "{v*,b*}", "{b*,*}", "{b,a}*", "{c,a}/**/*", "{a,a}/x", "**/{b,x}", "{**/b,a/x}",
     "*{-b,}/*.txt", "x*/{b,a}", "a/{x,b}", "a/{,x}", "{a,c}/{x,b}", "x{a,b}/{b,a}",
     "**/{a,b}/k", "{a/x,c/b/d}", "c/**/b", "a\\/x", ".*/*"].each do |pat|
      puts "#{pat}: #{Dir.glob(pat).inspect}"
      puts "  dotmatch: #{Dir.glob(pat, File::FNM_DOTMATCH).inspect}"
      puts "  unsorted: #{Dir.glob(pat, sort: false).sort.inspect}"
    end
    p Dir.glob("**/*", base: "c")
    p Dir.glob("**/", base: "c")
    p Dir.glob(["**/b", "{b,a}*"])
    p Dir["{b,b}", "*/{b,x}"]
    r = []
    Dir.glob("{c,a}/**/*") { |f| r << f }
    p r
  end
ensure
  files.each { |f| File.delete(File.join(dir, f)) }
  dirs.reverse_each { |d| Dir.rmdir(File.join(dir, d)) }
  Dir.rmdir(dir)
end
