# Dir::Tmpname.create of tmpdir: the name, the block's arguments and the
# retry on Errno::EEXIST.
require "tmpdir"

def t(n)
  puts "#{n} #{yield.inspect}"
rescue => e
  puts "#{n} #{e.class}: #{e.message.sub(/under '.*'/, "under D")}"
end

def shape(path) = File.basename(path).sub(/\d{8}-\d+-[0-9a-z]+/, "X")

t(:string) { Dir::Tmpname.create("x") { |q| q }.class }
t(:name) { shape(Dir::Tmpname.create("pre") { }) }
t(:array) { shape(Dir::Tmpname.create(["a/b", ".t x"]) { }) }
t(:parent) { File.dirname(Dir::Tmpname.create("x", "some/dir") { }) }
t(:args) do
  got = nil
  path = Dir::Tmpname.create("x", "d", mode: 1) { |p, n, o, d| got = [p.class, n, o, d] }
  [got, path.start_with?("d/x")]
end
t(:defaults) do
  got = nil
  Dir::Tmpname.create("x") { |_, n, o, d| got = [n, o, d] }
  got
end
t(:retry) do
  seen = []
  path = Dir::Tmpname.create(["x", ".y"]) do |_, n|
    seen << n
    raise Errno::EEXIST if seen.size < 3
  end
  [seen, shape(path)]
end
calls = 0
t(:max_try) { Dir::Tmpname.create("x", max_try: 2) { calls += 1; raise Errno::EEXIST } }
t(:max_try_calls) { calls }
t(:other_error) { Dir::Tmpname.create("x") { raise Errno::ENOENT, "gone" } }
t(:empty_parent) { Dir::Tmpname.create("x", "") { } }
t(:bad_prefix) { Dir::Tmpname.create(1) { } }
t(:bad_suffix) { Dir::Tmpname.create(["a", 2]) { } }
t(:exclusive) do
  mask = File.umask(022)
  begin
    path = Dir::Tmpname.create("x") { |p| File.open(p, File::WRONLY | File::CREAT | File::EXCL, 0600).close }
    r = [File.exist?(path), File.stat(path).mode & 0777]
    File.unlink(path)
    r
  ensure
    File.umask(mask)
  end
end
t(:false_suffix) { shape(Dir::Tmpname.create(["x", false]) { }) }
t(:nil_suffix) { shape(Dir::Tmpname.create(["x", nil]) { }) }
t(:sym_prefix) { Dir::Tmpname.create(:x) { } }
t(:sym_suffix) { Dir::Tmpname.create(["x", :y]) { } }
t(:nil_prefix) { Dir::Tmpname.create(nil) { } }
t(:relative) do
  got = nil
  path = Dir::Tmpname.create("x", "d/e") { |_, _, _, d| got = d }
  [got, File.dirname(path)]
end
t(:max_try_zero) { Dir::Tmpname.create("x", max_try: 0) { raise Errno::EEXIST } }
t(:tmpdir) { Dir::Tmpname.tmpdir == Dir.tmpdir }
