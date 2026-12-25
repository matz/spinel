# A path argument is a String, a Pathname, or a list of them. Anything else is
# a TypeError before the disk is touched, not the name its to_s spells.
require "fileutils"
require "pathname"
require "tmpdir"

def try
  p yield
rescue SystemCallError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    try { FileUtils.mkdir(1) }
    try { FileUtils.mkdir(nil) }
    try { FileUtils.mkdir_p(nil) }
    try { FileUtils.mkdir_p("") }
    try { FileUtils.touch(["a", nil]) }
    try { FileUtils.rm(nil) }
    try { FileUtils.rm_rf(nil) }
    try { FileUtils.rm_rf(["a", 2]) }
    try { FileUtils.chmod(0o600, nil) }
    try { FileUtils.cd(nil) }
    p Dir.children(".")

    try { FileUtils.mkdir_p([Pathname.new("p/q"), ["r", "s"]]) }
    p Dir.children(".").sort
    try { FileUtils.rm_r([Pathname.new("p"), ["r"]]) }
    p Dir.children(".")
  end
end
