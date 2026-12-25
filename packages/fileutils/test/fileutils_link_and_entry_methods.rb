# ln_sf, ln_sr, cp_lr, link_entry, copy_entry, copy_stream, remove_dir and
# safe_unlink, and the relative: and target_directory: options of ln_s.
require "fileutils"
require "stringio"
require "tmpdir"

def try
  p yield
rescue SystemCallError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    FileUtils.mkdir_p(["d/e/f", "g/h"])
    File.write("a", "aaa")
    File.write("d/x", "xx")
    File.symlink("d", "dl")
    File.symlink("a", "al")

    try { FileUtils.ln_sf("a", "al") }
    try { FileUtils.ln_sf("d/x", "al", verbose: true) }
    p File.readlink("al")
    try { FileUtils.ln_s("d/x", "dl", force: true, target_directory: false) }
    p File.readlink("dl")
    try { FileUtils.ln_s(["a", "al"], "n", target_directory: false) }

    try { FileUtils.ln_sr("a", "d/e/f", verbose: true) }
    try { FileUtils.ln_sr("d/x", "g/h/x1", verbose: true) }
    try { FileUtils.ln_sr("d/x", "d/x2", verbose: true) }
    try { FileUtils.ln_sr("./d/../a", "top", verbose: true) }
    try { FileUtils.ln_sr(["a", "d/x"], "g", verbose: true) }
    try { FileUtils.ln_s("d/x", "g/rel", relative: true) }
    try { FileUtils.ln_sr("a", "g/rel", force: true, verbose: true) }
    p File.read("d/e/f/a"), File.read("g/h/x1"), File.readlink("g/rel")

    try { FileUtils.cp_lr("d", "hard") }
    p File.identical?("d/x", "hard/x"), Dir.glob("hard/**/*").sort
    try { FileUtils.cp_lr("d/x", "hard") }
    try { FileUtils.cp_lr("a", "hard/x", remove_destination: true) }
    p File.read("hard/x")
    try { FileUtils.link_entry("a", "a2") }
    p File.identical?("a", "a2")

    try { FileUtils.copy_entry("al", "al2") }
    p File.readlink("al2")
    try { FileUtils.copy_entry("al", "al3", false, true) }
    p File.symlink?("al3"), File.read("al3")
    try { FileUtils.copy_entry("d", "g") }
    p Dir.children("g").sort

    out = StringIO.new
    FileUtils.copy_stream(StringIO.new("stream"), out)
    p out.string

    try { FileUtils.remove_dir("a") }
    try { FileUtils.safe_unlink(["a", "missing"]) }
    FileUtils.remove_dir("hard")
    FileUtils.remove_dir("missing", true)
    p File.exist?("a"), File.exist?("hard")
  end
end
