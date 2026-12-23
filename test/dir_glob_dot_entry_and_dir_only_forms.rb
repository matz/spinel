require 'tmpdir'
Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    Dir.mkdir("a"); Dir.mkdir("a/b")
    p Dir.glob(".*")
    p Dir.glob("a/**/")
    p Dir.glob("a/.*")
    p((Dir.glob("*", "x") rescue $!.class))
  end
end
