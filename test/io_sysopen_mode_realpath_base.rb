# IO.sysopen reads its mode as File.open does, a String or flags, and a permission of 0 is 0. File.realpath and
# File.realdirpath take a base, which an absolute path leaves unused.
require "tmpdir"
D = "#{Dir.tmpdir}/spinel-frs-#{Process.pid}"
def e = (p yield) rescue puts("#{$!.class}: #{$!.message.sub(D, "D")}")
d = D
Dir.mkdir(d)
f = "#{d}/f"
def go(path, *a)
  fd = IO.sysopen(path, *a)
  IO.for_fd(fd).close
  :ok
end
e { go(f, "w") }
e { go(f, "r") }
e { go(f, "r+") }
e { go(f, "a", 0o600) }
e { go(f, "wx") }
e { go(f, "zz") }
e { go(f, "rb:utf-8") }
e { go(f, nil) }
e { go(f, "r", nil) }
e { go(f, 0) }
e { go(f, 1.5) }
e { go(f, :r) }
e { go(f, "") }
e { go("#{d}/none", "r") }
e { go("#{d}/p", "w", 0o600) }
e { File.stat("#{d}/p").mode.to_s(8) }
e { go("#{d}/z", File::WRONLY | File::CREAT, 0) }
e { File.stat("#{d}/z").mode.to_s(8) }
class M; def to_str = "r"; end
class N; def to_int = 0; end
e { go(f, M.new) }
e { go(f, N.new) }
class O; end
e { go(f, O.new) }
e { go(f, [1]) }
modes = ["r", File::RDONLY, nil, "q"]
e { modes.map { |m| go(f, m) } }
r = File.realpath(d)
e { File.realpath("f", d) == "#{r}/f" }
e { File.realpath("/", "/usr") }
e { File.realpath(d, "/usr") == r }
e { File.realpath("f", nil) }
e { File.realpath("nope", d) }
e { File.realdirpath("f", d) == "#{r}/f" }
e { File.realdirpath("nope", d) == "#{r}/nope" }
e { File.realdirpath("/", "/usr") }
e { File.realdirpath("/usr", d) }
e { File.realdirpath("usr", "/") }
e { File.realdirpath("f", nil) == "#{Dir.pwd}/f" }
e { File.realdirpath("..", d) == File.dirname(r) }
e { File.realpath("f", 5) }
Dir.children(d).each { |x| File.delete("#{d}/#{x}") }
Dir.rmdir(d)
