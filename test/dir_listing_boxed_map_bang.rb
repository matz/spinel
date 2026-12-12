# Dir.entries and Dir.children answer a new Array, which a boxed holder that
# a map! stores another kind into builds as the general Array.
require "tmpdir"
root = File.join(Dir.tmpdir, "spinel_dir_listing_map_#{Process.pid}")
Dir.mkdir(root) unless Dir.exist?(root)
File.write("#{root}/a", "x")
File.write("#{root}/b", "x")

Entry = Struct.new(:name)

def entries(dir, all)
  list = all ? Dir.entries(dir) : nil
  list.map! { |e| Entry.new(e) }
  list.map(&:name).sort
end
p entries(root, true)

kids = Dir.children(root)
kids = nil if kids.empty?
kids.map! { |e| Entry.new(e) }
p kids.map(&:name).sort

File.delete("#{root}/a"); File.delete("#{root}/b")
Dir.rmdir(root)
