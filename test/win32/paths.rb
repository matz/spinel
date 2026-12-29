# The roots of paths on Windows: a drive's "C:/", a share's
# "//server/share" (or with backslashes, "\\?\C:\" among them), and a
# drive's path with no root, "C:x". windows.yml runs this under CRuby and
# as a program spinel compiled, and compares the two outputs: the answers
# name the working directory, which only the run knows.
B = 92.chr

def show(label, value)
  puts "#{label}: #{value.inspect}"
end

roots = ["//", "//h", "//h/", "//h/s", "//h/s/", "//h/s/x", "//h/s/..",
         "//h/s/x/../..", "//h/s/x/y", "//?/C:/x", "//?/C:", "//?/UNC/h/s/x",
         "C:/", "C:/x", "C:/x/..", "/x", "C:x", "C:", "C:x/y"]
roots.each do |s|
  w = s.tr("/", B)
  show("expand_path #{s}", File.expand_path(s))
  show("expand_path #{w}", File.expand_path(w))
  show("dirname #{s}", File.dirname(s))
  show("absolute_path? #{s}", File.absolute_path?(s))
end

show("C:x from C:/foo", File.expand_path("C:x", "C:/foo"))
show("C:x from D:/foo", File.expand_path("C:x", "D:/foo"))
show("D:x", File.expand_path("D:x"))
show("x from //h/s", File.expand_path("x", "//h/s"))
show("/x from //h/s/y", File.expand_path("/x", "//h/s/y"))
show("/x from D:base", File.expand_path("/x", "D:base"))
show("/x from C:base", File.expand_path("/x", "C:base"))
show("absolute_path C:x", File.absolute_path("C:x"))

# A share on this machine: the administrative share of the drive of the
# working directory, when Windows serves it
here = Dir.pwd
share = "//localhost/" + here[0] + "$" + here[2..]
if File.directory?(share)
  File.write("paths_share.txt", "x")
  show("glob on a share", Dir.glob(share + "/paths_share*").map { |f| f[share.size..] })
  show("dirname on a share", File.dirname(share + "/paths_share.txt") == share)
  show("expand_path on a share", File.expand_path(share + "/a/../paths_share.txt") == share + "/paths_share.txt")
  show("read on a share", File.read(share + "/paths_share.txt"))
  File.delete("paths_share.txt")
else
  puts "no share"
end
