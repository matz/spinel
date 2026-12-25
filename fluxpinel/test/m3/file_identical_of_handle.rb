require "socket"
require "tmpdir"
# File.identical? takes an open File by its descriptor, and a UNIXSocket has no path
def try
  p yield
rescue TypeError, IOError => e
  puts "#{e.class}: #{e.message}"
end
def readable(v) = File.readable?(v)
def base(v) = File.basename(v)
Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    a, b = UNIXSocket.pair
    s = UNIXServer.new("u.sock")
    c = UNIXSocket.new("u.sock")
    [a, c, s, "x"].each do |v|
      try { readable(v) }
      try { base(v) }
    end
    r, w = IO.pipe
    File.write("q1", "1")
    File.write("q2", "2")
    f = File.open("q1")
    File.rename("q2", "q1")
    g = [f, "q1"]
    try { File.identical?(f, "q1") }
    try { File.identical?(g[0], g[1]) }
    try { File.identical?(g[0], g[0]) }
    File.delete("q1")
    try { File.identical?(f, f) }
    try { File.identical?(g[0], g[0]) }
    try { File.identical?(r, r) }
    try { File.identical?(r, "u.sock") }
    try { File.identical?(a, a) }
    f.close
    try { File.identical?(f, f) }
    try { File.identical?(g[0], "u.sock") }
    [a, b, s, c, r, w].each(&:close)
  end
end
