# A program's own Hash#each or a module's in Hash takes no option away from spawn
class Hash
  def each(&b) = super
end
pid = spawn("sh", "-c", "exit 4", chdir: "/")
Process.wait(pid)
p $?.exitstatus
