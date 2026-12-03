# Kernel.system / ::Kernel.system with options, trailing braced options Hash,
# [prog, argv0] pair and signaled child formatting for exception: true.
# An unrelated class's singleton `system` must not disable the options rewrite.
class SystemProbe
  def self.system(*)
    :probe
  end
end

p SystemProbe.system("x")
p Kernel.system("true", exception: true)
p ::Kernel.system("true", exception: true)
p Kernel.system({"SPX_K" => "k"}, "sh", "-c", "echo $SPX_K", out: File::NULL, exception: true)

begin
  Kernel.system("false", exception: true)
rescue RuntimeError => e
  puts e.message
end

p system("true", { exception: true })
p system("sh", "-c", "echo hidden; exit 2", { out: File::NULL })
p Kernel.system("true", { out: File::NULL, exception: true })

begin
  system("false", { exception: true })
rescue RuntimeError => e
  puts e.message
end

begin
  system(["sh", "mysh"], "-c", "exit 7", exception: true)
rescue RuntimeError => e
  puts e.message
end

begin
  system({"SPX_P" => "1"}, ["sh", "mysh"], "-c", "exit 5", exception: true)
rescue RuntimeError => e
  puts e.message
end

begin
  system("sh", "-c", "kill -9 $$", exception: true)
rescue RuntimeError => e
  puts e.message
end
