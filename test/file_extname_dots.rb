# File.extname skips every dot a name leads with ("..", "...a" have no
# extension) and reads the name before its trailing slashes ("x.rb/" is
# ".rb"); File.basename(path, ".*") strips that same extension.
%w[. .. ... .a ..a ...a .a.b .a. a. a.. a.b. foo.rb. a.rb x.rb/ x.rb// a/b.c/
   /a/.b a/.. /. x.rb/. a.b/c a/b].each do |s|
  p [s, File.extname(s), File.basename(s, ".*"), File.basename(s, ".rb")]
end
p File.basename("...rb", ".*"), File.basename("...rb", ".rb")
n = 2
p File.extname("v#{n}.rb/"), File.basename("..#{n}", ".*")
