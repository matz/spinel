require "tmpdir"

Dir.mktmpdir("spinel_glob_arr_") do |dir|
  File.write(File.join(dir, "a1.rb"), "")
  File.write(File.join(dir, "a2.rb"), "")
  File.write(File.join(dir, "b1.txt"), "")
  File.write(File.join(dir, ".hidden.rb"), "")
  Dir.mkdir(File.join(dir, "sub"))
  File.write(File.join(dir, "sub", "c1.rb"), "")

  # Array literal with lone base:
  p Dir.glob(["*.rb", "*.txt"], base: dir)
  # Duplicate matches across patterns stay duplicated in pattern order
  p Dir.glob(["a1.rb", "a*.rb"], base: dir)
  # Empty array with base:
  p Dir.glob([], base: dir)
  # Array variable with base:
  pats = ["*.txt", "sub/*.rb"]
  p Dir.glob(pats, base: dir)
  # Boxed variable holding either Array or String with base:
  [true, false].each do |flag|
    dyn = flag ? ["*.txt", "a1.rb"] : "*.txt"
    p Dir.glob(dyn, base: dir)
  end
  # Array with flags: and base:
  p Dir.glob(["*.rb", "*.txt"], flags: File::FNM_DOTMATCH, base: dir)
  # Array with positional flags and base:
  p Dir.glob(["*.rb", "*.txt"], File::FNM_DOTMATCH, base: dir)
  # Array with sort: false and base: (check sorted content for determinism)
  p Dir.glob(["*.txt", "*.rb"], base: dir, sort: false).sort
  # Array with base: nil (relative to cwd)
  Dir.chdir(dir) do
    p Dir.glob(["a1.rb", "*.txt"], base: nil)
    # Array with positional flags (no keywords)
    p Dir.glob(["*.rb"], File::FNM_DOTMATCH)
  end
end
