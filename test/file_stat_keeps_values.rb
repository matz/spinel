# spinel: gc-stress
# A File::Stat of a path keeps the values it read when it was made, whatever happens to the path later.
require "tmpdir"

Seen = Struct.new(:stat)

def show(label, st)
  puts "#{label}: #{st.size} bytes, mtime #{st.mtime.to_i}, mode #{(st.mode & 0777).to_s(8)}, #{st.ftype}, file? #{st.file?}, zero? #{st.zero?}"
end

Dir.mktmpdir do |dir|
  path = File.join(dir, "a.txt")
  link = File.join(dir, "link")
  File.write(path, "abc")
  File.chmod(0640, path)
  File.utime(Time.at(1_000_000_000), Time.at(1_000_000_000), path)
  sleep 0.05   # so that the link has a later birth time than its target
  File.symlink(path, link)

  stat = File.stat(path)
  lstat = File.lstat(path)
  file_lstat = File.open(path) { |f| f.lstat }
  created = File::Stat.new(path)
  through = File.stat(link)
  itself = File.lstat(link)
  link_size = itself.size
  held = [[File.stat(path)], { stat: File.stat(path) }, Seen.new(File.stat(path))]
  puts "as the open file's: #{File.open(path) { |f| f.stat.inspect == stat.inspect && f.stat == stat }}"
  begin
    births = [stat.birthtime, lstat.birthtime, file_lstat.birthtime, itself.birthtime]
  rescue NotImplementedError
    births = nil
  end

  File.write(path, "changed")
  File.chmod(0600, path)
  later = File.stat(path)
  show("File.stat", stat)
  show("File.lstat", lstat)
  show("File#lstat", file_lstat)
  show("File::Stat.new", created)
  show("through a link", through)
  puts "changed file: #{later.size} bytes, equal #{stat == later}, order #{stat <=> later}, same times #{stat == lstat}"

  File.delete(path)
  show("deleted", stat)
  puts "held: #{held[0][0].size}, #{held[1][:stat].size}, #{held[2].stat.size}"
  Dir.mkdir(path)
  puts "now a directory: #{stat.ftype}, directory? #{stat.directory?}, new stat #{File.stat(path).ftype}"
  puts "birth times kept: #{births.nil? || births == [stat.birthtime, lstat.birthtime, file_lstat.birthtime, itself.birthtime]}"
  puts "the link's own birth time: #{births.nil? || itself.birthtime > stat.birthtime}"

  File.delete(link)
  puts "link: #{itself.ftype}, symlink? #{itself.symlink?}, size kept #{itself.size == link_size}"
end
