# File.absolute_path keeps a leading "~" as a file name, in the path and in
# the base; File.expand_path is the one that expands it to a home.
p File.absolute_path("~", "/r")
p File.absolute_path("~/x", "/r")
p File.absolute_path("~root", "/r")
p File.absolute_path("~no_such_user_here/x", "/r")
p File.absolute_path("x", "/r/./a/..")
p File.absolute_path("/a/../b")
p File.absolute_path("x", "~") == File.join(Dir.pwd, "~", "x")
p File.absolute_path("~") == File.join(Dir.pwd, "~")
p File.send(:absolute_path, "~", "/r")
p File.expand_path("~") == ENV["HOME"]
p File.expand_path("x", "~") == File.join(ENV["HOME"], "x")
