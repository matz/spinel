# `Kernel.system(...)` in a def of the program's own `system` takes the keywords, given or not, as the builtin does.
$stdout.sync = true
class Shell
  def system(*a, **k) = Kernel.system(*a, **k)
  def loud = system("echo one")
  def quiet = system("echo two", out: File::NULL)
  def env = system({ "Q" => "three" }, "echo $Q")
end

sh = Shell.new
p sh.loud, sh.quiet, sh.env, sh.system("exit 3")
begin
  sh.system("exit 3", exception: true)
rescue => e
  p e.class, e.message
end

def system(*a, **k)
  puts "run #{a.last}"
  Kernel.system(*a, **k)
end
p system("echo four")
p system("echo", "five", out: File::NULL)
