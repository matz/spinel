# Dir.glob with unclosed "{" returns [] (matching CRuby), both with and without
# matching literal filenames, after "**/", under FNM_NOESCAPE, and with escaped "\{".
require "tmpdir"

dir = File.join(Dir.tmpdir, "spinel_globbrace_#{Process.pid}")
Dir.mkdir(dir)
begin
  Dir.mkdir(File.join(dir, "sub"))
  %w[a b a}b {x a{b,c a}{ a}{ . a{c b{c].each do |name|
    next if name == "."
    File.write(File.join(dir, name), "")
  end
  File.write(File.join(dir, "a}{."), "")
  File.write(File.join(dir, "{{{a"), "")
  File.write(File.join(dir, "sub", "{x"), "")
  File.write(File.join(dir, "sub", "a{b,c"), "")
  File.write(File.join(dir, "\\a"), "")
  File.write(File.join(dir, "\\b"), "")

  Dir.chdir(dir) do
    p Dir.glob("a}{.")
    p Dir.glob("{x")
    p Dir.glob("{{{a")
    p Dir.glob("a{b,c")
    p Dir.glob("{a,b}{c")
    p Dir.glob("sub/{x")
    p Dir.glob("**/{x")
    p Dir.glob("**/a{b,c")
    p Dir.glob("{a,{b,c}")
    p Dir.glob("{")
    p Dir.glob("a}b")
    p Dir.glob("\\{x")
    p Dir.glob("a\\{b,c")
    p Dir.glob("\\{x", File::FNM_NOESCAPE)
    p Dir.glob("\\{a,b}", File::FNM_NOESCAPE)
    p Dir.glob("{a,b}", base: dir)
    p Dir.glob("a}{.", base: dir)
    p Dir.glob(["{x", "a", "a{b,c", "b"])
  end
ensure
  %w[a b a}b {x a{b,c a}{ a}{ a}{. {{{a \\a \\b].each do |f|
    path = File.join(dir, f)
    File.delete(path) if File.exist?(path)
  end
  %w[{x a{b,c].each do |f|
    path = File.join(dir, "sub", f)
    File.delete(path) if File.exist?(path)
  end
  %w[a}{. a}{.].each do |f|
    path = File.join(dir, f)
    File.delete(path) if File.exist?(path)
  end
  %w[a{c b{c].each do |f|
    path = File.join(dir, f)
    File.delete(path) if File.exist?(path)
  end
  Dir.rmdir(File.join(dir, "sub")) if Dir.exist?(File.join(dir, "sub"))
  Dir.rmdir(dir) if Dir.exist?(dir)
end
