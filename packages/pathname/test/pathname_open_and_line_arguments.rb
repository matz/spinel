# #open without a block and with mode:/perm:, #sysopen, #each_line's
# arguments, #mkpath(mode:), #rmtree's options, #utime with nil and
# #realpath under a base.
require "pathname"
require "tmpdir"

def try
  p yield
rescue SystemCallError, TypeError => e
  puts e.class
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  Dir.chdir(dir) do
    f = Pathname.new("f.txt")

    try { f.open("w") { |io| io.write("ab\ncd\nef\n") } }
    try { io = f.open; r = [io.class, io.read]; io.close; r }
    try { f.open(mode: "r") { |io| io.gets } }
    try { f.open(mode: "a") { |io| io.write("gh") } }
    try { f.open("r", mode: "r") { |io| io.gets } }
    try { f.open("r", nope: 1) { |io| io.gets } }
    try { Pathname.new("p.txt").open("w", 0o600) { }; File.stat("p.txt").mode.to_s(8) }
    try { Pathname.new("q.txt").open(mode: "w", perm: 0o600) { }; File.stat("q.txt").mode.to_s(8) }
    try { Pathname.new("nope").open { |io| io.read } }

    try { fd = f.sysopen; io = IO.for_fd(fd); s = io.gets; io.close; s }
    try { fd = Pathname.new("s.txt").sysopen("w", 0o600); io = IO.for_fd(fd, "w"); io.write("x"); io.close; File.read("s.txt") }
    try { f.sysopen("q") }

    a = []
    try { f.each_line(chomp: true) { |l| a << l } }
    try { f.each_line("c") { |l| a << l } }
    try { f.each_line(2) { |l| a << l } }
    try { f.each_line("d", 2, chomp: true) { |l| a << l } }
    p a
    try { f.each_line(chomp: true).to_a }

    try { Pathname.new("m/n").mkpath(mode: 0o700).class }
    try { File.stat("m/n").mode.to_s(8) }
    try { Pathname.new("m").rmtree(noop: true); File.exist?("m") }
    try { Pathname.new("m").rmtree(secure: false); File.exist?("m") }

    try { f.utime(0, 0); r = f.utime(nil, nil); [r, f.mtime.year > 2000] }

    Dir.mkdir("sub")
    File.write("sub/in.txt", "")
    try { Pathname.new("in.txt").realpath("sub").relative_path_from(Pathname.new(dir)) }
    try { Pathname.new("in.txt").realpath(Pathname.new(dir) + "sub").basename }
    try { Pathname.new("new.txt").realdirpath("sub").relative_path_from(Pathname.new(dir)) }
    try { Pathname.new("nope").realpath("sub") }
  end
end
