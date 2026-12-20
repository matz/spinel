# A top-level hook can be the only one in the library. It must survive
# an early return, and ensure must return void to the host.
at_exit { $stderr.puts "exit hook" }
$kept = Object.new
ObjectSpace.define_finalizer($kept, proc { |id| $stderr.puts "final" })
begin
  return
ensure
  $stderr.puts "init ensured"
end
$stderr.puts "unreachable"
