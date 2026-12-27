require "tmpdir"

dir = File.join(Dir.tmpdir, "sp_dir_break_test_#{$$}")
empty_dir = File.join(Dir.tmpdir, "sp_dir_break_empty_#{$$}")

begin
  Dir.mkdir(dir)
  Dir.mkdir(empty_dir)
  File.write("#{dir}/alpha.txt", "a")
  File.write("#{dir}/beta.txt", "b")

  p Dir.foreach(dir) { |e| break [:found, e] if e == "alpha.txt" }
  p Dir.foreach(dir) { |e| break if e == "alpha.txt" }
  p Dir.foreach(dir) { |e| break :never if e == "missing" }
  p Dir.foreach(dir) { |e| e }
  p Dir.foreach(dir) { |e| [1].each { break :inner }; e }

  p Dir.each_child(dir) { |e| break 42 if e == "beta.txt" }
  p Dir.each_child(dir) { |e| break if e == "beta.txt" }
  p Dir.each_child(dir) { |e| break :never if e == "missing" }
  p Dir.each_child(dir) { |e| e }
  p Dir.each_child(empty_dir) { |e| break :nope }

  p Dir.glob("#{dir}/*.txt") { |e| break File.basename(e) if e.end_with?("alpha.txt") }
  p Dir.glob("#{dir}/*.txt") { |e| break if e.end_with?("alpha.txt") }
  p Dir.glob("#{dir}/*.txt") { |e| break :never if e.end_with?("missing") }
  p Dir.glob("#{dir}/*.txt") { |e| e }

  # Dead breaks blanked by fold_static_is_a / fold_case_when_classes must still return nil
  x = "not_an_array"
  p Dir.foreach(dir) { |e| break :nope if x.is_a?(Array) }
  p Dir.each_child(dir) { |e| break :nope if x.is_a?(Array) }
  p Dir.glob("#{dir}/*.txt") { |e| break :nope if x.is_a?(Array) }
  a = [1]
  p Dir.foreach(dir) { |e| case a; when Hash; break :nope; end }

  # Dead breaks assigned into typed non-boxed pointer sinks (masgn local, ivar, Data#with, return, Struct)
  s = "init"
  s, t = Dir.foreach(dir) { |e| break :nope if x.is_a?(Array) }
  p [s, t]

  class Holder
    attr_reader :s
    def initialize
      @s = "init"
    end
    def clear(dir, x)
      @s, t = Dir.foreach(dir) { |e| break :nope if x.is_a?(Array) }
      [@s, t]
    end
  end
  p Holder.new.clear(dir, x)

  Box = Data.define(:a)
  b = Box.new(a: [1]).with(a: Dir.foreach(dir) { |e| break :nope if x.is_a?(Array) })
  p b.a

  class Item; end
  ObjBox = Data.define(:a)
  ob1 = ObjBox.new(a: Item.new)
  ob2 = ObjBox.new(a: Dir.foreach(dir) { |e| break :nope if x.is_a?(Array) })
  p [ob1.a.class, ob2.a]

  class Pt
    attr_reader :v
    def initialize(v)
      @v = v
    end
  end
  def maybe_pt(dir, x, flag)
    return Pt.new(1) if flag
    Dir.foreach(dir) { |e| break :nope if x.is_a?(Array) }
  end
  p maybe_pt(dir, x, true).v
  p maybe_pt(dir, x, false).nil?

  Pair = Struct.new(:a)
  pr = Pair.new("before")
  seen = []
  pr[:a], u = Dir.foreach(dir) { |e| seen << e if e.end_with?(".txt"); break :nope if x.is_a?(Array) }
  p [pr[:a], u, seen.sort]

  # Streaming File.foreach / IO.foreach with dead and live breaks
  fpath = "#{dir}/alpha.txt"
  p File.foreach(fpath) { |l| break :nope if x.is_a?(Array) }
  p IO.foreach(fpath) { |l| break :nope if x.is_a?(Array) }
  p File.foreach(fpath) { |l| break [:line, l.strip] }
  p IO.foreach(fpath) { |l| break [:ioline, l.strip] }
ensure
  File.delete("#{dir}/alpha.txt") if File.exist?("#{dir}/alpha.txt")
  File.delete("#{dir}/beta.txt") if File.exist?("#{dir}/beta.txt")
  Dir.rmdir(dir) if Dir.exist?(dir)
  Dir.rmdir(empty_dir) if Dir.exist?(empty_dir)
end
