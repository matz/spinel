require "tmpdir"

system("true")
begin
  system("true", 3 => [Dir.tmpdir, "w"])
rescue Errno::EISDIR => e
  p [:eisdir, e.class, $?]
end

class BadCmd
  def to_str
    begin
      Process.spawn("true", 3 => [Dir.tmpdir, "w"])
    rescue Errno::EISDIR
    end
    123
  end
end

system("true")
begin
  system(BadCmd.new)
rescue TypeError => e
  p [:typeerr, e.class, $?.exitstatus]
end
