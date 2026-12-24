# Which path each source goes to, and what the copy keeps: a source that is its
# own destination is refused before anything is opened, a list needs a
# directory, a new file takes the source's mode, and a link in a tree stays one.
require "fileutils"
require "tmpdir"

def try
  p yield
rescue SystemCallError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    File.write("a", "aaa")
    File.write("b", "bb")
    File.chmod(0o755, "a")
    File.chmod(0o644, "b")
    File.symlink("a", "link")
    FileUtils.mkdir_p("d/sub")
    File.write("d/f", "f")
    File.symlink("f", "d/ln")
    File.symlink("d", "dlink")

    try { FileUtils.cp("a", "a") }
    try { FileUtils.cp("a", "link") }
    try { FileUtils.mv("a", "./a") }
    begin
      FileUtils.cp_r("d", "d")
    rescue ArgumentError => e
      puts e.message.sub(File.realpath("."), "<base>")
    end
    p File.read("a")

    try { FileUtils.cp(["a", "b"], "nodir") }
    try { FileUtils.mv(["a", "b"], "nodir") }
    p File.exist?("nodir")
    try { FileUtils.cp(["a", "b"], "d") }
    p Dir.children("d").sort

    File.umask(0022)   # the new file's mode is the source's less this
    try { FileUtils.cp("a", "c") }
    p File.stat("c").mode.to_s(8)
    File.utime(Time.at(5), Time.at(7), "a")
    try { FileUtils.cp("a", "kept", preserve: true) }
    p File.mtime("kept").to_i

    try { FileUtils.cp_r("d", "tree") }
    p File.readlink("tree/ln"), Dir.children("tree").sort
    try { FileUtils.cp_r("dlink", "followed") }
    p File.symlink?("followed"), Dir.children("followed").sort
    try { FileUtils.cp_r("dlink", "same_link", dereference_root: false) }
    p File.readlink("same_link")
    try { FileUtils.cp_r("d", "b") }
    try { FileUtils.cp_r("d", "b", remove_destination: true) }
    p File.directory?("b")

    try { FileUtils.mv("missing", "x") }
    try { FileUtils.mv("missing", "x", force: true) }
    try { FileUtils.mv("a", "moved") }
    try { FileUtils.mv(["moved", "c"], "d") }
    p File.exist?("moved"), File.exist?("d/moved")

    try { FileUtils.ln("d/f", "kept", force: true) }
    p File.read("kept")
    try { FileUtils.ln_s("d/f", "kept", force: true) }
    p File.readlink("kept")
  end
end
