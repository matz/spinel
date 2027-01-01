require_relative "iopath"
r, w = IO.pipe
p IOPath.path(r), IOPath.path(w), IOPath.path($stderr)
r.close
w.close
f = File.open("/dev/null", "r")
p IOPath.path(f), IOPath.path(f).frozen?
f.close
p IOPath.path(f)
