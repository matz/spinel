# spinel: not-cruby -- exercises --strict-require: Monitor without require "monitor" is a NameError, also as synchronize's receiver
require "tmpdir"

dir = File.join(Dir.tmpdir, "spinel_strict_mon_#{Process.pid}")
Dir.mkdir(dir)
begin
  rb = File.join(dir, "mon.rb")
  File.write(rb, <<~'RUBY')
    begin
      x = Monitor.new.synchronize { puts "in block"; 3 }
      p x
    rescue NameError => e
      p e.class
    end
    puts "after"
  RUBY
  bin = File.join(dir, "mon")
  ok = system("bin/spinel", "--strict-require", "-o", bin, rb, out: File::NULL, err: File::NULL)
  puts "build=#{ok}"
  puts IO.popen([bin], &:read)
ensure
  Dir.children(dir).each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
