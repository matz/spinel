require "tmpdir"

class Array
  def each
    123
  end
  private :each
end

dir = File.join(Dir.tmpdir, "sp_dir_reopen_#{$$}")
begin
  Dir.mkdir(dir)
  File.write("#{dir}/one.txt", "1")
  p Dir.foreach(dir) { |e| break [:hit, e] if e == "one.txt" }
  p Dir.each_child(dir) { |e| break e if e == "one.txt" }
  p Dir.glob("#{dir}/*.txt") { |e| break File.basename(e) }
  x = "str"
  p Dir.foreach(dir) { |e| break :nope if x.is_a?(Array) }
ensure
  File.delete("#{dir}/one.txt") if File.exist?("#{dir}/one.txt")
  Dir.rmdir(dir) if Dir.exist?(dir)
end
