# Pathname#sysopen honors "x" (File::EXCL) on write modes, rejects invalid
# access modes and NUL bytes, and handles nil/to_str modes matching CRuby.
require "pathname"
require "tmpdir"

class StrLike
  def initialize(s) = (@s = s)
  def to_str = @s
end

def try
  p yield
rescue SystemCallError => e
  puts e.class
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    existing = Pathname.new("existing.txt")
    File.write(existing.to_s, "orig")

    ["wx", "w+x", "wx+", "wxb", "wb+x", "wx:UTF-8", StrLike.new("wx")].each do |m|
      try { existing.sysopen(m) }
    end
    p File.read(existing.to_s)

    ["rx", "r+x", "ax", "a+x", "wX", "wxz", "wbt", "wtb", "rbt", "rw", "wfoo", "w ", "w\0x", "", ":UTF-8"].each do |m|
      try { existing.sysopen(m) }
    end
    p File.read(existing.to_s)

    try { existing.sysopen(:w) }
    try { existing.sysopen(true) }

    try do
      fd = existing.sysopen(nil)
      io = IO.for_fd(fd)
      s = io.read
      io.close
      s
    end

    fresh = Pathname.new("fresh.txt")
    try do
      fd = fresh.sysopen("wx", nil)
      io = IO.for_fd(fd, "w")
      io.write("created")
      io.close
      File.read(fresh.to_s)
    end

    fresh_rw = Pathname.new("fresh_rw.txt")
    try do
      fd = fresh_rw.sysopen("w+x", 0o600)
      io = IO.for_fd(fd, "w+")
      io.write("rw")
      io.rewind
      s = io.read
      io.close
      s
    end
  end
end
