# Default SIGINT (no Signal.trap) unwinding across File#gets with a populated
# TLS scratch buffer (SP_SIG_BLOCKING -> longjmp) must neither leak nor corrupt
# subsequent reads.
require "tmpdir"

path = File.join(Dir.tmpdir, "sp_gets_default_sigint_#{Process.pid}.txt")
File.write(path, ("A" * 4096) + "\nsecond\n")
begin
  File.open(path, "rb") do |f|
    first = f.gets
    puts "first=#{first.bytesize}"
    rescued = 0
    3.times do
      begin
        f.rewind
        Process.kill("INT", Process.pid)
        while f.gets
        end
      rescue Interrupt
        rescued += 1
      end
    end
    f.rewind
    after1 = f.gets
    after2 = f.gets
    puts "rescued=#{rescued} after1=#{after1.bytesize} after2=#{after2.inspect}"
  end
ensure
  File.delete(path) if File.exist?(path)
end
