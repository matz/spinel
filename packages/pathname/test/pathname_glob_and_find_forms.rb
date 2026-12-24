# Pathname.glob and #glob with a list of patterns, base:, sort: and a block;
# #find's answers, its Enumerator, Find.prune and a missing receiver.
require "pathname"
require "tmpdir"

def try
  p yield
rescue SystemCallError, TypeError, ArgumentError => e
  puts e.class
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    Dir.mkdir("t")
    Dir.mkdir("t/sub")
    File.write("t/a.rb", "")
    File.write("t/b.txt", "")
    File.write("t/sub/c.rb", "")
    t = Pathname.new("t")

    try { Pathname.glob("*", base: "t") }
    try { Pathname.glob(["t/*.rb", "t/*.txt"]) }
    try { Pathname.glob(Pathname.new("t/*"), sort: true) }
    try { Pathname.glob("t/*.rb") { |x| puts "got #{x}" } }
    try { Pathname.glob(nil) }

    try { t.glob("**/*.rb") }
    try { t.glob(["*.rb", "*.txt"]) }
    try { t.glob("*") { |x| puts "got #{x}" } }
    try { Pathname.new(".").glob("t/*.rb") }
    try { Pathname.new("nope").glob("*") }

    try { t.find { |x| puts x } }
    try { t.find.map(&:to_s).sort }
    try { t.find.first.class }
    seen = []
    t.find do |x|
      Find.prune if x.basename.to_s == "sub"
      seen << x.to_s
    end
    p seen
    Dir.chdir("t") { try { Pathname.new(".").find.map(&:to_s).sort } }
    try { Pathname.new("nope").find { |x| p x } }
    try { Pathname.new("nope").find.to_a }
  end
end
