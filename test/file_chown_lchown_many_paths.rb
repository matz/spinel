# File.chmod and File.chown take any number of paths; File.lchown and
# File.lchmod work on a link itself.
require "tmpdir"

def err
  yield
rescue SystemCallError, TypeError => e
  p e.class
  puts e.message
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    File.write("a", "")
    File.write("b", "")
    File.symlink("gone", "link")
    boxed = ["a", 1].first

    p File.chmod(0600, "a", "b")
    p File.stat("a").mode.to_s(8), File.stat("b").mode.to_s(8)
    p File.chmod(0640, boxed), File.stat("a").mode.to_s(8)
    p File.chmod(0600)
    p File.chown(nil, nil, "a", boxed, "b")
    p File.chown(Process.uid, -1, "a")
    p File.chown(nil, nil)

    p File.lchown(nil, Process.gid, "link", "a")
    p File.lchown(nil, nil, boxed)
    p File.lchown(nil, nil)
    p File.lchmod(0600, "a"), File.stat("a").mode.to_s(8)
    p File.lchmod(0600)

    err { File.lchown(nil, nil, "none") }
    err { File.lchmod(0600, "none") }
    err { File.chmod(0600, "b", nil) }
    err { File.lchown("x", nil, "a") }
    p File.respond_to?(:lchown)
  end
end
