# Comparing a file that is not there raises, and a file is not up to date with
# one of the very same time.
require "fileutils"
require "stringio"
require "tmpdir"

def try
  p yield
rescue SystemCallError => e
  puts "#{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    File.write("a", "abc" * 10_000)
    File.write("b", "abc" * 10_000)
    File.write("c", "abc" * 9_999 + "abd")
    try { FileUtils.compare_file("a", "b") }
    try { FileUtils.cmp("a", "c") }
    try { FileUtils.identical?("a", "missing") }
    try { FileUtils.compare_file("missing", "missing") }
    try { FileUtils.compare_stream(StringIO.new("ab"), StringIO.new("ab")) }
    try { FileUtils.compare_stream(StringIO.new("ab"), StringIO.new("abc")) }
    try { FileUtils.compare_stream(StringIO.new(""), StringIO.new("")) }
    try { File.open("a") { |x| File.open("b") { |y| FileUtils.compare_stream(x, y) } } }

    File.utime(Time.at(10), Time.at(10), "a")
    File.utime(Time.at(10), Time.at(10), "b")
    File.utime(Time.at(20), Time.at(20), "c")
    try { FileUtils.uptodate?("a", ["b"]) }
    try { FileUtils.uptodate?("c", ["a", "missing", "b"]) }
    try { FileUtils.uptodate?("a", ["c"]) }
    try { FileUtils.uptodate?("missing", ["a"]) }
    try { FileUtils.uptodate?("a", []) }
  end
end
