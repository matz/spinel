begin
  IO.popen("cat", "w", err: :err) { |io| io.puts "z" }
rescue Exception => e
  puts e.class, e.message
end
begin
  IO.popen("cat", "w") { |io| p io.class, io.sync, io.pid.class }
rescue Exception => e
  puts e.class, e.message
end
