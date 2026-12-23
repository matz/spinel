# File.size?, File.zero? and File.empty? of a path, a Pathname-like
# to_path object and an open IO.
require "tmpdir"
dir = Dir.mktmpdir("fx_size")
full = File.join(dir, "full")
none = File.join(dir, "none")
gone = File.join(dir, "gone")
File.write(full, "hello\n")
File.write(none, "")
class P
  def initialize(s) = @s = s
  def to_path = @s
end
p File.size?(full), File.size?(none), File.size?(gone)
p File.zero?(full), File.zero?(none), File.zero?(gone)
p File.empty?(full), File.empty?(none), File.empty?(gone)
p File.size?(P.new(full)), File.zero?(P.new(none)), File.empty?(P.new(gone))
File.open(full) { |f| p File.size?(f), File.zero?(f), File.empty?(f) }
File.open(none) { |f| p File.size?(f), File.zero?(f), File.empty?(f) }
p File.size?(dir).class, File.zero?(dir), File.empty?(dir)
p File.respond_to?(:size?), File.respond_to?(:zero?), File.respond_to?(:empty?)
[:size?, :zero?, :empty?].each do |m|
  begin
    File.send(m, 1.5)
  rescue TypeError => e
    p [m, e.class]
  end
  begin
    File.send(m)
  rescue ArgumentError => e
    p [m, e.class]
  end
end
[:size?, :zero?, :empty?].each do |m|
  [full + "\0suffix", P.new(full + "\0suffix"), "\0"].each do |a|
    begin
      File.send(m, a)
    rescue ArgumentError => e
      p [m, e.message]
    end
  end
end
File.delete(full, none)
Dir.rmdir(dir)
