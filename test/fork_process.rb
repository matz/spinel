# `Process.fork`, `Kernel.fork` and a blockless `fork` are Kernel#fork too:
# with a block the block runs in the child and the parent gets the pid;
# without one the child is handed nil and the parent the child's pid, and
# both go on from the call.
pid = Process.fork { puts "Process.fork child"; exit 2 }
Process.wait(pid)
puts "Process.fork parent: #{pid > 0} #{$?.exitstatus}"

pid = Kernel.fork { puts "Kernel.fork child" }
Process.wait(pid)
puts "Kernel.fork parent: #{pid > 0} #{$?.exitstatus}"

pid = fork
if pid.nil?
  puts "blockless child"
  exit 4
end
Process.wait(pid)
puts "blockless parent: #{pid > 0} #{$?.exitstatus}"

pid = Process.fork
if pid.nil?
  puts "blockless Process.fork child"
  exit 6
end
Process.wait(pid)
puts "blockless Process.fork parent: #{pid > 0} #{$?.exitstatus}"

def start(tag)
  Process.fork { puts "in a method: #{tag}" }
end
Process.wait(start("m"))
puts "done"
