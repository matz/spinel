require 'tmpdir'
Dir.chdir(Dir.mktmpdir)
Dir.mkdir("a"); Dir.mkdir("a/b")
p Dir.glob(".*")
p Dir.glob("a/**/")
p Dir.glob("a/.*")
p((Dir.glob("*", "x") rescue $!.class))
