# require, require_relative and load take a Pathname, or another object with
# to_path or to_str, as they take a String.
require "pathname"
require "tmpdir"

class ToPath
  def initialize(path) = @path = path
  def to_path = @path
end

class ToStr
  def initialize(path) = @path = path
  def to_str = @path
end

Dir.mktmpdir do |dir|
  %w[a b c d].each { |n| File.write("#{dir}/#{n}.rb", "puts #{n.inspect}\n") }
  p require(Pathname(dir).join("a"))
  p require(Pathname(dir).join("a.rb"))
  p require_relative(Pathname(dir).join("b"))
  p require(ToPath.new("#{dir}/c"))
  p Kernel.require(ToStr.new("#{dir}/d.rb"))
  p load(Pathname(dir).join("a.rb"))

  File.write("#{dir}/right.rb", "puts :right\n")
  File.write("#{dir}/wrong.rb", "puts :wrong\n")
  cls_req = Class.new
  cls_req.define_singleton_method(:to_path) { "#{dir}/right" }
  cls_req.define_singleton_method(:to_str) { "#{dir}/wrong" }
  p require(cls_req)

  mod_load = Module.new
  mod_load.define_singleton_method(:to_path) { "#{dir}/right.rb" }
  mod_load.define_singleton_method(:to_str) { "#{dir}/wrong.rb" }
  p load(mod_load)

  cls_bad = Class.new
  cls_bad.define_singleton_method(:to_path) { 123 }
  cls_bad.define_singleton_method(:to_str) { "#{dir}/wrong.rb" }
  begin
    require(cls_bad)
  rescue TypeError => e
    puts e.message
  end
end

[3, nil, :sym].each do |x|
  require x
rescue TypeError => e
  puts e.message
end
begin
  require Pathname("no/such/file")
rescue LoadError => e
  puts e.message
  p e.path
end
class NulPath
  def to_path = "hello\0x"
  def to_str = "wrong"
end
begin
  require NulPath.new
rescue ArgumentError => e
  p e.message
end
