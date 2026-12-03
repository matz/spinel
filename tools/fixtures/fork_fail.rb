# Kernel#fork, block and plain forms, while tools/fixtures/fork_interpose.c
# makes fork(2) fail; SPINEL_TEST_FORK_THREAD starts a thread first
t = ENV["SPINEL_TEST_FORK_THREAD"] ? Thread.new { sleep 0.3 } : nil
begin
  pid = fork { exit 7 }
  Process.wait(pid)
  puts "block: exit #{$?.exitstatus}"
rescue SystemCallError => e
  puts "block: #{e.class}: #{e.message}"
end
begin
  pid = fork
  exit!(3) if pid.nil?
  Process.wait(pid)
  puts "plain: exit #{$?.exitstatus}"
rescue SystemCallError => e
  puts "plain: #{e.class}: #{e.message}"
end
t.join if t
