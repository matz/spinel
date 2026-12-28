# A print whose one argument is a splat prints $_ when the splat is empty, as
# a print with no arguments does: a bare print, an IO's and a StringIO's. It
# printed nothing (print_va with no values).
require "stringio"
require "tmpdir"

def show(parts)
  $_ = "last\n"
  print(*parts)
  print(*parts.first(0))
  io = StringIO.new
  io.print(*parts.first(0))
  io.print(*parts)
  io.string
end

def to_file(parts)
  $_ = "file line\n"
  path = File.join(Dir.tmpdir, "print_splat_last_line_#{Process.pid}")
  File.open(path, "w") do |f|
    f.print(*parts.first(0))
    f.print(*parts)
  end
  out = File.read(path)
  File.delete(path)
  out
end

def none(parts)
  print(*parts.first(0))
  "-"
end

order = []
picks = { io: StringIO.new }
def blk_line(parts)
  $_ = "blk\n"
  [1].each { print(*parts.first(0)) }
end

puts show(["a", "b\n"]).inspect
puts to_file(["x", "y\n"]).inspect
puts none(["z"])
blk_line(["w"])
picks.fetch((order << :recv; :io)).print(*(order << :args; []))
rec = StringIO.new
(order << :recv; rec).print(*(order << :args; []))
p order

# a nil receiver of &. skips the splat
def nav(io, log)
  $_ = "nav\n"
  r = io&.print(*(log << :args; []))
  [r, log]
end
p nav(nil, [])