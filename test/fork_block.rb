# Kernel#fork with a block: the block runs in the child, which ends after it
# with status 0, with the status an `exit` in it names, or with 1 after an
# uncaught raise; the parent is handed the child's pid. The child runs the
# at_exit hooks it registers, as CRuby's does; its write to a captured local
# does not reach the parent; and the parent's buffered output is written
# before the fork, so the child does not write it again.
greeting = "hello"
count = 0
pid = fork do
  count += 1
  puts "child: #{greeting} #{count}"
end
Process.wait(pid)
puts "parent: #{pid > 0} #{$?.exitstatus} #{count}"

pid = fork { exit 3 }
Process.wait(pid)
puts "exit: #{$?.exitstatus}"

pid = fork do
  at_exit { puts "child at_exit" }
  puts "child body"
  exit 5
end
Process.wait(pid)
puts "hooked exit: #{$?.exitstatus}"

pid = fork do
  $stderr.reopen(File::NULL)
  raise "boom"
end
Process.wait(pid)
puts "raise: #{$?.exitstatus}"

def spawn_child(tag)
  fork { puts "in a method: #{tag}" }
end
Process.wait(spawn_child("m"))
puts "done"
