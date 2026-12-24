# parents:, mtime:, nocreate:, force: and noop: change what the methods do and
# answer, not only what verbose: prints.
require "fileutils"
require "tmpdir"

def try
  p yield
rescue SystemCallError => e
  puts "#{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    FileUtils.mkdir_p(["a/b/c", "a/x", "k/l/m"])
    try { FileUtils.rmdir("k/l/m", parents: true) }
    try { FileUtils.rmdir("a/b/c/", parents: true) }
    p Dir.glob("**/*").sort
    try { FileUtils.rmdir("a", parents: true) }

    try { FileUtils.touch("new", mtime: Time.at(5)) }
    p File.mtime("new").to_i
    try { FileUtils.touch("new", mtime: 9, nocreate: true) }
    p File.mtime("new").to_i
    begin
      FileUtils.touch("gone", nocreate: true)
    rescue SystemCallError => e
      p e.class
    end
    p File.exist?("gone")

    try { FileUtils.chmod_R(0o700, "gone") }
    try { FileUtils.chmod_R(0o700, ["gone", "a"], force: true) }
    p File.stat("a/x").mode.to_s(8)

    p FileUtils.mkdir("n", noop: true), FileUtils.rmdir("a/x", noop: true)
    p FileUtils.rm("new", noop: true), FileUtils.rm_rf("a", noop: true)
    p FileUtils.touch("n", noop: true), FileUtils.chmod(0o600, "new", noop: true)
    p FileUtils.mkdir_p("n/m", noop: true)
    p Dir.glob("**/*").sort
  end
end
