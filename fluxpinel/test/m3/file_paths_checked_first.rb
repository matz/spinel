# File.delete, chmod and utime convert each path once and check them all before they change a file. File.join reads
# nested Arrays, a File::Stat is no path, and Dir.foreach with no block opens the directory when it is walked
require "tmpdir"
class Flip; def initialize(*a) = @a = a; def to_path = @a.size > 1 ? @a.shift : @a[0]; end
def t
  yield
rescue SystemCallError, ArgumentError, TypeError => e
  "#{e.class}: #{e.message}"
end
Dir.mktmpdir do |d|
  Dir.chdir(d) do
    make = -> { %w[a b c].each { |x| File.write(x, x) } }
    left = -> { Dir.children(".").sort }
    make[]
    p t { File.delete(Flip.new("a", "b")) }, left[]
    make[]
    p t { File.delete("a", "b\0", "c") }, left[], t { File.unlink("a", "missing", "c") }, left[]
    make[]
    m = +"a"
    other = Object.new
    other.define_singleton_method(:to_path) { m.replace("c"); "b" }
    p t { File.delete(m, other) }, left[]
    make[]
    s = File.stat("a")
    p t { File.read(s) }, t { File.write(s, "zz") }, File.read("a"), t { File.size(s) }, t { File.exist?(s) }, t { File.identical?(s, "a") }
    modes = -> { %w[a b c].map { |x| File.stat(x).mode.to_s(8) } }
    times = -> { %w[a b c].map { |x| File.mtime(x).to_i } }
    File.chmod(0644, "a", "b", "c")
    p t { File.chmod(0600, "a", "b\0") }, modes[], t { File.chmod(0600, "a", nil) }, modes[]
    p t { File.chmod(0600, "a", "missing", "c") }, modes[], t { File.chmod(0640, Flip.new("b", "c")) }, modes[], File.chmod(0600)
    File.utime(1, 1, "a", "b", "c")
    p t { File.utime(5, 5, "a", "b\0") }, times[], t { File.utime(5, 5, "a", "missing", "c") }, times[]
    p t { File.utime(7, 7, Flip.new("b", "c")) }, times[], File.utime(1, 1)
    p t { File.join(["a", "b\0"]) }, t { File.join(["a", ["b\0", "c"]], "d") }, File.join(["a", "b"], "c"), File.join("a", ["b", ["c"]]), File.join([])
    r = ["a"]
    r << r
    p t { File.join(r) }, t { File.join([1, "b\0"]) }, t { File.join([Flip.new("q\0")]) }, File.join([Flip.new("q", "r")])
    p t { Dir.glob("*", base: "x\0") }, t { Dir.glob("*", base: 5) }, Dir.glob("*", base: Flip.new(".")).sort, Dir.glob("*", base: nil).sort
    e = Dir.foreach("sub")
    p e.class, t { e.to_a }
    Dir.mkdir("sub")
    File.write("sub/f", "hi")
    p e.to_a.sort, e, Dir.each_child("sub").to_a, t { Dir.foreach("d\0").to_a }, t { Dir.each_child("d\0") { } }

    # Path snapshots: mutating a path String in a later argument's conversion does not change the path or bypass NUL checks
    p1 = +"aa"
    File.write("aa", "ok")
    o1 = Object.new
    o1.define_singleton_method(:to_path) { p1.replace("x"); "ln" }
    p File.link(p1, o1), File.read("ln")
    p2 = +"sym_target"
    o2 = Object.new
    o2.define_singleton_method(:to_path) { p2.replace("Z"); "sy" }
    p File.symlink(p2, o2), File.readlink("sy")
    p3 = +"aa"
    o3 = Object.new
    o3.define_singleton_method(:to_path) { p3.clear; "rn" }
    p File.rename(p3, o3), File.exist?("aa"), File.read("rn")
    p4 = +"w123"
    d4 = Object.new
    d4.define_singleton_method(:to_s) { p4.replace("z\0y"); "hello" }
    p File.write(p4, d4), File.read("w123"), File.exist?("z")
    p5 = +"w123"
    n5 = Object.new
    n5.define_singleton_method(:to_int) { p5.replace("z\0y"); 2 }
    p t { File.truncate(p5, n5) }, File.read("w123")
    p6 = +"rel_name"
    o6 = Object.new
    o6.define_singleton_method(:to_path) { p6.replace("x\0y"); "/base" }
    p File.expand_path(p6, o6)
    p t { File::Stat.new("rn\0") }, t { IO.sysopen("rn\0") }
    io = File.open("rn")
    p t { io.reopen("rn\0") }
    p7 = +"rn"
    m7 = Object.new
    m7.define_singleton_method(:to_str) { p7.replace("x\0"); "r" }
    p io.reopen(p7, m7).read
    io.close

    # Blockless Dir.foreach, Dir.each_child and File.foreach do not call inspect on a path object until inspected
    bad_dir = Object.new
    bad_dir.define_singleton_method(:to_path) { "sub" }
    bad_dir.define_singleton_method(:inspect) { raise "boom" }
    ed1 = Dir.foreach(bad_dir)
    ed2 = Dir.each_child(bad_dir)
    p ed1.class, ed1.to_a.sort, ed2.class, ed2.to_a.sort
    p (ed1.inspect rescue $!.message), (ed2.inspect rescue $!.message)
    bad_file = Object.new
    bad_file.define_singleton_method(:to_path) { "sub/f" }
    bad_file.define_singleton_method(:inspect) { raise "boom" }
    ef = File.foreach(bad_file)
    p ef.class, ef.to_a, (ef.inspect rescue $!.message)
  end
end
